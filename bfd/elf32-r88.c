/* Rocket88 ELF support for BFD.
   Copyright (C) 2026 Free Software Foundation, Inc.

   This file is part of BFD, the Binary File Descriptor library.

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

/* The object format is defined by docs/ELF.md in
   https://github.com/SlithyMatt/r88-backends.  */

#include "sysdep.h"
#include "bfd.h"
#include "libbfd.h"
#include "elf-bfd.h"
#include "elf/r88.h"
#include "elf32-r88.h"
#include "libiberty.h"
#include "hashtab.h"
#include "safe-ctype.h"

static reloc_howto_type r88_elf_howto_table[] =
{
  HOWTO (R_R88_NONE, 0, 0, 0, false, 0, complain_overflow_dont,
	 bfd_elf_generic_reloc, "R_R88_NONE", false, 0, 0, false),

  /* S + A, in 8 bits, signed or unsigned.  */
  HOWTO (R_R88_8, 0, 1, 8, false, 0, complain_overflow_bitfield,
	 bfd_elf_generic_reloc, "R_R88_8", false, 0, 0xff, false),

  /* S' + A, in 16 bits.  */
  HOWTO (R_R88_16, 0, 2, 16, false, 0, complain_overflow_bitfield,
	 bfd_elf_generic_reloc, "R_R88_16", false, 0, 0xffff, false),

  /* A jump or call: as R_R88_16, but marks the reference as a call.  */
  HOWTO (R_R88_CALL16, 0, 2, 16, false, 0, complain_overflow_bitfield,
	 bfd_elf_generic_reloc, "R_R88_CALL16", false, 0, 0xffff, false),

  /* (S' + A) & 0xff  */
  HOWTO (R_R88_LO8, 0, 1, 8, false, 0, complain_overflow_dont,
	 bfd_elf_generic_reloc, "R_R88_LO8", false, 0, 0xff, false),

  /* ((S' + A) >> 8) & 0xff  */
  HOWTO (R_R88_HI8, 8, 1, 8, false, 0, complain_overflow_dont,
	 bfd_elf_generic_reloc, "R_R88_HI8", false, 0, 0xff, false),

  /* S + A - P, in -128..127.  The assembler's addend includes the -1 that
     makes it relative to the next instruction.  */
  HOWTO (R_R88_PCREL8, 0, 1, 8, true, 0, complain_overflow_signed,
	 bfd_elf_generic_reloc, "R_R88_PCREL8", false, 0, 0xff, true),

  HOWTO (R_R88_32, 0, 4, 32, false, 0, complain_overflow_dont,
	 bfd_elf_generic_reloc, "R_R88_32", false, 0, 0xffffffff, false),

  /* PAGE(S + A): the bank page that holds the target.  */
  HOWTO (R_R88_PAGE16, 0, 2, 16, false, 0, complain_overflow_unsigned,
	 bfd_elf_generic_reloc, "R_R88_PAGE16", false, 0, 0xffff, false),

  HOWTO (R_R88_PAGE_LO8, 0, 1, 8, false, 0, complain_overflow_dont,
	 bfd_elf_generic_reloc, "R_R88_PAGE_LO8", false, 0, 0xff, false),

  HOWTO (R_R88_PAGE_HI8, 8, 1, 8, false, 0, complain_overflow_dont,
	 bfd_elf_generic_reloc, "R_R88_PAGE_HI8", false, 0, 0xff, false),
};

struct r88_reloc_map
{
  bfd_reloc_code_real_type bfd_reloc_val;
  unsigned int elf_reloc_val;
};

static const struct r88_reloc_map r88_reloc_map[] =
{
  { BFD_RELOC_NONE,		R_R88_NONE },
  { BFD_RELOC_8,		R_R88_8 },
  { BFD_RELOC_16,		R_R88_16 },
  { BFD_RELOC_R88_CALL16,	R_R88_CALL16 },
  { BFD_RELOC_R88_LO8,		R_R88_LO8 },
  { BFD_RELOC_R88_HI8,		R_R88_HI8 },
  { BFD_RELOC_8_PCREL,		R_R88_PCREL8 },
  { BFD_RELOC_32,		R_R88_32 },
  { BFD_RELOC_R88_PAGE16,	R_R88_PAGE16 },
  { BFD_RELOC_R88_PAGE_LO8,	R_R88_PAGE_LO8 },
  { BFD_RELOC_R88_PAGE_HI8,	R_R88_PAGE_HI8 },
};

static reloc_howto_type *
r88_reloc_type_lookup (bfd *abfd ATTRIBUTE_UNUSED,
		       bfd_reloc_code_real_type code)
{
  unsigned int i;

  for (i = 0; i < sizeof (r88_reloc_map) / sizeof (r88_reloc_map[0]); i++)
    if (r88_reloc_map[i].bfd_reloc_val == code)
      return &r88_elf_howto_table[r88_reloc_map[i].elf_reloc_val];
  return NULL;
}

static reloc_howto_type *
r88_reloc_name_lookup (bfd *abfd ATTRIBUTE_UNUSED, const char *r_name)
{
  unsigned int i;

  for (i = 0; i < sizeof (r88_elf_howto_table) / sizeof (r88_elf_howto_table[0]); i++)
    if (r88_elf_howto_table[i].name != NULL
	&& strcasecmp (r88_elf_howto_table[i].name, r_name) == 0)
      return &r88_elf_howto_table[i];
  return NULL;
}

static bool
r88_info_to_howto_rela (bfd *abfd, arelent *cache_ptr,
			Elf_Internal_Rela *dst)
{
  unsigned int r_type = ELF32_R_TYPE (dst->r_info);

  if (r_type >= (unsigned int) R_R88_max)
    {
      /* xgettext:c-format */
      _bfd_error_handler (_("%pB: unsupported relocation type %#x"),
			  abfd, r_type);
      bfd_set_error (bfd_error_bad_value);
      return false;
    }
  cache_ptr->howto = &r88_elf_howto_table[r_type];
  return true;
}

/* The value of an absolute symbol the board's linker script defines, for
   PAGE relocations.  */

static bool
r88_page_param (struct bfd_link_info *info, const char *name, bfd_vma *value)
{
  struct bfd_link_hash_entry *h;

  h = bfd_link_hash_lookup (info->hash, name, false, false, true);
  if (h == NULL
      || (h->type != bfd_link_hash_defined
	  && h->type != bfd_link_hash_defweak))
    return false;
  *value = h->u.def.value;
  if (h->u.def.section->output_section != NULL)
    *value += (h->u.def.section->output_section->vma
	       + h->u.def.section->output_offset);
  return true;
}

/* PAGE(x) = (LMA(x) - __bank_page_base) >> __bank_page_shift, where x is
   at VMA in section SEC.  */

static bool
r88_page (struct bfd_link_info *info, bfd *input_bfd, asection *sec,
	  bfd_vma vma, bfd_vma *page)
{
  bfd_vma base, shift, lma;

  if (!r88_page_param (info, "__bank_page_base", &base)
      || !r88_page_param (info, "__bank_page_shift", &shift))
    {
      _bfd_error_handler
	/* xgettext:c-format */
	(_("%pB: PAGE relocations need __bank_page_base and __bank_page_shift"
	   " (the board's linker script defines them)"), input_bfd);
      return false;
    }
  lma = vma;
  if (sec != NULL && sec->output_section != NULL)
    lma = vma - sec->output_section->vma + sec->output_section->lma;
  *page = (lma - base) >> shift;
  return true;
}

/* Banked code (docs/DESIGN.md 7.2 in r88-backends).

   An output section named .bank<P> is a code bank: its VMA is the code
   window, its LMA the bank's page.  Code there can only run while that
   page is mapped into the window, so ld sends these references to it
   through a stub in .bank_stubs, which is in the main code bank:

   - a call or jump (R_R88_CALL16) from anywhere but the same bank;
   - the address of a function (R_R88_16, R_R88_LO8, R_R88_HI8 against an
     STT_FUNC symbol), from anywhere, so a function pointer always works.

   The stub maps the callee's page, calls it, maps the window's previous
   page back and returns.  It keeps every register and the flags, in both
   directions, and keeps its state on the stack, so it is reentrant: an
   interrupt handler can call banked code even if it interrupted a stub.

   The board's linker script defines the window's page register,
   __bank_select, and its width in bytes, __bank_select_width (1 or 2).

   .bank_stubs holds two routines that all stubs share, then 15 bytes per
   stub.  A stub:

	php ; php ; php ; php	; 4 bytes on the stack, F0-F3
	jsr __r88_bank_save	; F0-F1 = the window's page; map page P
	.2byte P
	jsr target
	jmp __r88_bank_ret	; restore the page; return with A B C P

   The sizes don't depend on the register's width (unused instructions are
   NOPs), so the stubs are sized before the script's symbols have values. */

#define R88_OP_NOP	0x00
#define R88_OP_LDA_IND	0x16
#define R88_OP_PLA	0x17
#define R88_OP_LDA_ABS	0x15
#define R88_OP_STA_ABS	0x1D
#define R88_OP_STA_IND	0x1E
#define R88_OP_PHA	0x1F
#define R88_OP_LDB_IND	0x26
#define R88_OP_PLB	0x27
#define R88_OP_PHB	0x2F
#define R88_OP_LDC_A	0x31
#define R88_OP_PLC	0x37
#define R88_OP_PHC	0x3F
#define R88_OP_JMP	0x45
#define R88_OP_JSR	0x4D
#define R88_OP_ADD_IMM	0x84
#define R88_OP_ADCZ	0x88
#define R88_OP_PHP	0xE7
#define R88_OP_RTS	0xF2
#define R88_OP_RTI	0xF3
#define R88_OP_LBCS	0xFA
#define R88_OP_INC_BC	0xFD
#define R88_OP_DEC_BC	0xFE

#define R88_SAVE_SIZE	49
#define R88_RET_SIZE	31
#define R88_COMMON_SIZE	(R88_SAVE_SIZE + R88_RET_SIZE)
#define R88_STUB_SIZE	15

/* A stub's target: an offset in an input section.  */
struct r88_stub
{
  asection *sec;
  bfd_vma offset;
  unsigned int index;		/* Its place in .bank_stubs.  */
  const char *name;		/* For messages and the stub's symbol.  */
};

struct r88_link_hash_table
{
  struct elf_link_hash_table elf;
  asection *stub_sec;		/* .bank_stubs, from ld.  */
  htab_t stubs;			/* struct r88_stub, by target.  */
  struct r88_stub **list;	/* By index.  */
  unsigned int nstubs, list_alloc;
};

#define r88_hash_table(info)					\
  (elf_hash_table_id (elf_hash_table (info)) == R88_ELF_DATA		\
   ? (struct r88_link_hash_table *) (info)->hash : NULL)

static hashval_t
r88_stub_hash (const void *p)
{
  const struct r88_stub *e = (const struct r88_stub *) p;

  return htab_hash_pointer (e->sec) ^ (hashval_t) (e->offset * 31);
}

static int
r88_stub_eq (const void *a, const void *b)
{
  const struct r88_stub *x = (const struct r88_stub *) a;
  const struct r88_stub *y = (const struct r88_stub *) b;

  return x->sec == y->sec && x->offset == y->offset;
}

static void
r88_link_hash_table_free (bfd *obfd)
{
  struct r88_link_hash_table *htab
    = (struct r88_link_hash_table *) obfd->link.hash;

  if (htab->stubs != NULL)
    htab_delete (htab->stubs);
  free (htab->list);
  _bfd_elf_link_hash_table_free (obfd);
}

static struct bfd_link_hash_table *
r88_link_hash_table_create (bfd *abfd)
{
  struct r88_link_hash_table *htab = bfd_zmalloc (sizeof (*htab));

  if (htab == NULL)
    return NULL;
  if (!_bfd_elf_link_hash_table_init (&htab->elf, abfd,
				      _bfd_elf_link_hash_newfunc,
				      sizeof (struct elf_link_hash_entry)))
    {
      free (htab);
      return NULL;
    }
  htab->elf.root.hash_table_free = r88_link_hash_table_free;
  return &htab->elf.root;
}

/* Whether output section SEC is a code bank: .bank<digits>.  */

static bool
r88_is_bank (const asection *sec)
{
  const char *p;

  if (sec == NULL || sec->name == NULL || !startswith (sec->name, ".bank"))
    return false;
  p = sec->name + 5;
  if (*p == 0)
    return false;
  for (; *p != 0; p++)
    if (!ISDIGIT (*p))
      return false;
  return true;
}

/* What a relocation in INPUT_SECTION of ABFD points at: the section and
   offset of S + A, whether S is a function, and a name for messages.
   False if it points at nothing that can be in a bank.  */

static bool
r88_reloc_target (bfd *abfd, Elf_Internal_Sym *local_syms,
		  const Elf_Internal_Rela *rel, asection **secp,
		  bfd_vma *offsetp, bool *is_funcp, const char **namep)
{
  Elf_Internal_Shdr *symtab_hdr = &elf_symtab_hdr (abfd);
  unsigned long r_symndx = ELF32_R_SYM (rel->r_info);

  if (r_symndx < symtab_hdr->sh_info)
    {
      Elf_Internal_Sym *isym;

      if (local_syms == NULL)
	return false;
      isym = local_syms + r_symndx;
      *secp = bfd_section_from_elf_index (abfd, isym->st_shndx);
      if (*secp == NULL)
	return false;
      *offsetp = (ELF_ST_TYPE (isym->st_info) == STT_SECTION
		  ? 0 : isym->st_value) + rel->r_addend;
      *is_funcp = ELF_ST_TYPE (isym->st_info) == STT_FUNC;
      *namep = bfd_elf_string_from_elf_section (abfd, symtab_hdr->sh_link,
						isym->st_name);
      if (*namep == NULL || **namep == 0)
	*namep = bfd_section_name (*secp);
    }
  else
    {
      struct elf_link_hash_entry *h
	= elf_sym_hashes (abfd)[r_symndx - symtab_hdr->sh_info];

      while (h->root.type == bfd_link_hash_indirect
	     || h->root.type == bfd_link_hash_warning)
	h = (struct elf_link_hash_entry *) h->root.u.i.link;
      if (h->root.type != bfd_link_hash_defined
	  && h->root.type != bfd_link_hash_defweak)
	return false;
      *secp = h->root.u.def.section;
      *offsetp = h->root.u.def.value + rel->r_addend;
      *is_funcp = h->type == STT_FUNC;
      *namep = h->root.root.string;
    }
  return (*secp)->output_section != NULL;
}

/* Whether a relocation of type R_TYPE in INPUT_SECTION to the target in
   SEC goes through a stub.  */

static bool
r88_needs_stub (int r_type, asection *input_section, asection *sec,
		bool is_func)
{
  if (!r88_is_bank (sec->output_section))
    return false;
  switch (r_type)
    {
    case R_R88_CALL16:
      return input_section->output_section != sec->output_section;
    case R_R88_16:
    case R_R88_LO8:
    case R_R88_HI8:
      return is_func;
    default:
      return false;
    }
}

static struct r88_stub *
r88_find_stub (struct r88_link_hash_table *htab, asection *sec,
	       bfd_vma offset)
{
  struct r88_stub key;

  if (htab == NULL || htab->stubs == NULL)
    return NULL;
  key.sec = sec;
  key.offset = offset;
  return (struct r88_stub *) htab_find (htab->stubs, &key);
}

/* Called by ld before addresses are assigned, with the input section that
   holds the stubs.  Finds every reference that needs a stub, and sizes
   STUB_SEC for them.  */

/* Name a place in .bank_stubs, for disassembly and debuggers: a local
   function symbol, as ARM names its veneers.  */

static bool
r88_stub_symbol (struct bfd_link_info *info, asection *s, const char *name,
		 unsigned int index, bfd_vma value)
{
  struct bfd_link_hash_entry *bh = NULL;
  struct elf_link_hash_entry *h;
  char *tmp = NULL;

  if (bfd_link_hash_lookup (info->hash, name, false, false, false) != NULL)
    {
      /* Two local functions with the same name, in different files.  */
      tmp = bfd_malloc (strlen (name) + 16);
      if (tmp == NULL)
	return false;
      sprintf (tmp, "%s.%u", name, index);
      name = tmp;
    }
  if (!_bfd_generic_link_add_one_symbol (info, s->owner, name, BSF_GLOBAL, s,
					 value, NULL, true, false, &bh))
    {
      free (tmp);
      return false;
    }
  h = (struct elf_link_hash_entry *) bh;
  h->type = ELF_ST_INFO (STB_LOCAL, STT_FUNC);
  h->forced_local = 1;
  free (tmp);
  return true;
}

bool
elf32_r88_size_stubs (bfd *output_bfd ATTRIBUTE_UNUSED,
		      struct bfd_link_info *info, asection *stub_sec)
{
  struct r88_link_hash_table *htab = r88_hash_table (info);
  bfd *ibfd;

  if (htab == NULL)
    return true;
  htab->stub_sec = stub_sec;
  if (htab->stubs == NULL)
    {
      htab->stubs = htab_try_create (64, r88_stub_hash, r88_stub_eq, free);
      if (htab->stubs == NULL)
	return false;
    }

  for (ibfd = info->input_bfds; ibfd != NULL; ibfd = ibfd->link.next)
    {
      Elf_Internal_Shdr *symtab_hdr;
      Elf_Internal_Sym *local_syms = NULL;
      asection *isec;

      if (bfd_get_flavour (ibfd) != bfd_target_elf_flavour
	  || elf_elfheader (ibfd)->e_machine != EM_R88)
	continue;
      symtab_hdr = &elf_symtab_hdr (ibfd);
      if (symtab_hdr->sh_info != 0)
	{
	  local_syms = (Elf_Internal_Sym *) symtab_hdr->contents;
	  if (local_syms == NULL)
	    local_syms = bfd_elf_get_elf_syms (ibfd, symtab_hdr,
					       symtab_hdr->sh_info, 0,
					       NULL, NULL, NULL);
	  if (local_syms == NULL)
	    return false;
	}

      for (isec = ibfd->sections; isec != NULL; isec = isec->next)
	{
	  Elf_Internal_Rela *relocs, *rel, *relend;

	  if ((isec->flags & SEC_RELOC) == 0 || isec->reloc_count == 0
	      || (isec->flags & SEC_ALLOC) == 0
	      || isec->output_section == NULL
	      || bfd_is_abs_section (isec->output_section)
	      || discarded_section (isec))
	    continue;
	  relocs = _bfd_elf_link_read_relocs (ibfd, isec, NULL, NULL,
					      info->keep_memory);
	  if (relocs == NULL)
	    return false;
	  relend = relocs + isec->reloc_count;
	  for (rel = relocs; rel < relend; rel++)
	    {
	      int r_type = ELF32_R_TYPE (rel->r_info);
	      asection *sec;
	      bfd_vma offset;
	      bool is_func;
	      const char *name;
	      struct r88_stub key, *e;
	      void **slot;

	      if (!r88_reloc_target (ibfd, local_syms, rel, &sec, &offset,
				     &is_func, &name)
		  || !r88_needs_stub (r_type, isec, sec, is_func))
		continue;
	      key.sec = sec;
	      key.offset = offset;
	      slot = htab_find_slot (htab->stubs, &key, INSERT);
	      if (slot == NULL)
		return false;
	      if (*slot != NULL)
		continue;
	      e = (struct r88_stub *) bfd_malloc (sizeof (*e));
	      if (e == NULL)
		return false;
	      *e = key;
	      e->index = htab->nstubs++;
	      e->name = name;
	      *slot = e;
	      if (htab->nstubs > htab->list_alloc)
		{
		  htab->list_alloc = htab->list_alloc ? htab->list_alloc * 2
						      : 64;
		  htab->list = bfd_realloc (htab->list, htab->list_alloc
						     * sizeof (*htab->list));
		  if (htab->list == NULL)
		    return false;
		}
	      htab->list[e->index] = e;
	    }
	  if (elf_section_data (isec)->relocs != relocs)
	    free (relocs);
	}
      if (local_syms != NULL && symtab_hdr->contents != (unsigned char *) local_syms)
	free (local_syms);
    }

  stub_sec->size = htab->nstubs ? R88_COMMON_SIZE
				  + htab->nstubs * R88_STUB_SIZE : 0;
  if (htab->nstubs != 0)
    {
      unsigned int i;

      if (!r88_stub_symbol (info, stub_sec, "__r88_bank_save", 0, 0)
	  || !r88_stub_symbol (info, stub_sec, "__r88_bank_ret", 0,
			       R88_SAVE_SIZE))
	return false;
      for (i = 0; i < htab->nstubs; i++)
	{
	  const char *name = htab->list[i]->name;
	  char *sym = bfd_malloc (strlen (name) + sizeof "__bank_stub_");
	  bool ok;

	  if (sym == NULL)
	    return false;
	  sprintf (sym, "__bank_stub_%s", name);
	  ok = r88_stub_symbol (info, stub_sec, sym, i,
				R88_COMMON_SIZE + i * R88_STUB_SIZE);
	  free (sym);
	  if (!ok)
	    return false;
	}
    }
  return true;
}

static bfd_vma
r88_stub_vma (struct r88_link_hash_table *htab, const struct r88_stub *e)
{
  return (htab->stub_sec->output_section->vma + htab->stub_sec->output_offset
	  + R88_COMMON_SIZE + e->index * R88_STUB_SIZE);
}

static bfd_byte *
r88_put_abs (bfd_byte *p, int opcode, bfd_vma addr)
{
  p[0] = opcode;
  p[1] = addr & 0xff;
  p[2] = (addr >> 8) & 0xff;
  return p + 3;
}

/* An absolute access to the second byte of the page register, or NOPs
   when the register is one byte.  */

static bfd_byte *
r88_put_sel_hi (bfd_byte *p, int opcode, bfd_vma sel, int width)
{
  if (width == 2)
    return r88_put_abs (p, opcode, sel + 1);
  memset (p, R88_OP_NOP, 3);
  return p + 3;
}

/* Called by ld once addresses and the script's symbols are final: writes
   .bank_stubs.  */

bool
elf32_r88_build_stubs (struct bfd_link_info *info)
{
  struct r88_link_hash_table *htab = r88_hash_table (info);
  asection *s;
  bfd_byte *p;
  bfd_vma sel, width, base, save, ret;
  unsigned int i;

  if (htab == NULL || htab->stub_sec == NULL || htab->nstubs == 0)
    return true;
  s = htab->stub_sec;
  if (!r88_page_param (info, "__bank_select", &sel)
      || !r88_page_param (info, "__bank_select_width", &width)
      || (width != 1 && width != 2))
    {
      _bfd_error_handler
	(_("calls into code banks need __bank_select and __bank_select_width"
	   " (1 or 2), which the board's linker script defines"));
      bfd_set_error (bfd_error_bad_value);
      return false;
    }
  s->contents = (bfd_byte *) bfd_zalloc (s->owner, s->size);
  if (s->contents == NULL)
    return false;
  s->alloced = 1;
  base = s->output_section->vma + s->output_offset;
  save = base;
  ret = base + R88_SAVE_SIZE;
  p = s->contents;

  /* __r88_bank_save.  On entry: [ret to the stub, F0..F3, ret], with the
     page P after the stub's jsr.  Puts the window's page in F0-F1, maps P,
     and returns past P with A, B and C as they were.  */
  *p++ = R88_OP_PHA;
  *p++ = R88_OP_PHB;
  *p++ = R88_OP_PHC;			/* C+0 B+1 A+2 r+3 F0+5 */
  *p++ = R88_OP_LBCS;
  for (i = 0; i < 5; i++)
    *p++ = R88_OP_INC_BC;		/* BC = &F0 */
  p = r88_put_abs (p, R88_OP_LDA_ABS, sel);
  *p++ = R88_OP_STA_IND;
  *p++ = R88_OP_INC_BC;			/* &F1 */
  p = r88_put_sel_hi (p, R88_OP_LDA_ABS, sel, width);
  *p++ = width == 2 ? R88_OP_STA_IND : R88_OP_NOP;
  for (i = 0; i < 3; i++)
    *p++ = R88_OP_DEC_BC;		/* &r: return past P */
  *p++ = R88_OP_LDA_IND;
  *p++ = R88_OP_ADD_IMM;
  *p++ = 2;
  *p++ = R88_OP_STA_IND;
  *p++ = R88_OP_INC_BC;
  *p++ = R88_OP_LDA_IND;
  *p++ = R88_OP_ADCZ;
  *p++ = R88_OP_STA_IND;
  *p++ = R88_OP_DEC_BC;			/* BC = r + 2 */
  *p++ = R88_OP_LDA_IND;
  *p++ = R88_OP_INC_BC;
  *p++ = R88_OP_LDB_IND;
  *p++ = R88_OP_LDC_A;
  *p++ = R88_OP_DEC_BC;
  *p++ = R88_OP_DEC_BC;			/* BC = r: P */
  *p++ = R88_OP_LDA_IND;
  p = r88_put_abs (p, R88_OP_STA_ABS, sel);
  *p++ = R88_OP_INC_BC;
  *p++ = R88_OP_LDA_IND;
  p = r88_put_sel_hi (p, R88_OP_STA_ABS, sel, width);
  *p++ = R88_OP_PLC;
  *p++ = R88_OP_PLB;
  *p++ = R88_OP_PLA;
  *p++ = R88_OP_RTS;
  BFD_ASSERT (p == s->contents + R88_SAVE_SIZE);

  /* __r88_bank_ret.  On entry: [F0..F3, ret], the callee's results in the
     registers.  Maps the page in F0-F1 back, makes F0-F3 an RTI frame of
     the results (C, B, A, P) and returns with RTI.  */
  *p++ = R88_OP_PHP;
  *p++ = R88_OP_PHA;
  *p++ = R88_OP_PHB;
  *p++ = R88_OP_PHC;			/* C+0 B+1 A+2 P+3 F0+4 */
  *p++ = R88_OP_LBCS;
  for (i = 0; i < 4; i++)
    *p++ = R88_OP_INC_BC;		/* &F0 */
  *p++ = R88_OP_LDA_IND;
  p = r88_put_abs (p, R88_OP_STA_ABS, sel);
  if (width == 2)
    {
      *p++ = R88_OP_INC_BC;
      *p++ = R88_OP_LDA_IND;
      p = r88_put_abs (p, R88_OP_STA_ABS, sel + 1);
      *p++ = R88_OP_DEC_BC;
    }
  else
    {
      memset (p, R88_OP_NOP, 6);
      p += 6;
    }
  for (i = 0; i < 4; i++)
    {
      *p++ = R88_OP_PLA;		/* C, B, A, P in turn */
      *p++ = R88_OP_STA_IND;		/* into F0, F1, F2, F3 */
      if (i < 3)
	*p++ = R88_OP_INC_BC;
    }
  *p++ = R88_OP_RTI;
  BFD_ASSERT (p == s->contents + R88_COMMON_SIZE);

  for (i = 0; i < htab->nstubs; i++)
    {
      struct r88_stub *e = htab->list[i];
      asection *sec = e->sec;
      bfd_vma target = sec->output_section->vma + sec->output_offset
		       + e->offset;
      bfd_vma page;

      if (!r88_page (info, sec->owner, sec, target, &page))
	return false;
      p = s->contents + R88_COMMON_SIZE + i * R88_STUB_SIZE;
      p[0] = p[1] = p[2] = p[3] = R88_OP_PHP;
      p = r88_put_abs (p + 4, R88_OP_JSR, save);
      *p++ = page & 0xff;
      *p++ = (page >> 8) & 0xff;
      p = r88_put_abs (p, R88_OP_JSR, target);
      r88_put_abs (p, R88_OP_JMP, ret);
    }
  return true;
}

static int
r88_elf_relocate_section (struct bfd_link_info *info,
			  bfd *input_bfd,
			  asection *input_section,
			  bfd_byte *contents,
			  Elf_Internal_Rela *relocs,
			  Elf_Internal_Sym *local_syms,
			  asection **local_sections)
{
  Elf_Internal_Shdr *symtab_hdr = &elf_symtab_hdr (input_bfd);
  struct elf_link_hash_entry **sym_hashes = elf_sym_hashes (input_bfd);
  struct r88_link_hash_table *htab = r88_hash_table (info);
  Elf_Internal_Rela *rel;
  Elf_Internal_Rela *relend = relocs + input_section->reloc_count;
  bool ok = true;

  for (rel = relocs; rel < relend; rel++)
    {
      reloc_howto_type *howto;
      unsigned long r_symndx = ELF32_R_SYM (rel->r_info);
      int r_type = ELF32_R_TYPE (rel->r_info);
      Elf_Internal_Sym *sym = NULL;
      asection *sec = NULL;
      struct elf_link_hash_entry *h = NULL;
      bfd_vma relocation, addend;
      bfd_reloc_status_type r;
      const char *name;
      char namebuf[128];
      bool is_func;

      if (r_type < 0 || r_type >= (int) R_R88_max)
	{
	  _bfd_error_handler (_("%pB: unsupported relocation type %#x"),
			      input_bfd, r_type);
	  bfd_set_error (bfd_error_bad_value);
	  ok = false;
	  continue;
	}
      howto = &r88_elf_howto_table[r_type];

      if (r_symndx < symtab_hdr->sh_info)
	{
	  sym = local_syms + r_symndx;
	  sec = local_sections[r_symndx];
	  relocation = _bfd_elf_rela_local_sym (info->output_bfd, sym, &sec,
						rel);
	  name = bfd_elf_string_from_elf_section (input_bfd,
						  symtab_hdr->sh_link,
						  sym->st_name);
	  if (name == NULL || *name == 0
	      || ELF_ST_TYPE (sym->st_info) == STT_SECTION)
	    {
	      /* A local label that gas turned into its section and an
		 offset (relative operands' addends are the offset - 1).  */
	      bfd_vma off = rel->r_addend + (r_type == R_R88_PCREL8);

	      snprintf (namebuf, sizeof namebuf, "%s+%#" PRIx64,
			bfd_section_name (sec), (uint64_t) off);
	      name = namebuf;
	    }
	  is_func = ELF_ST_TYPE (sym->st_info) == STT_FUNC;
	}
      else
	{
	  bool unresolved_reloc, warned, ignored;

	  RELOC_FOR_GLOBAL_SYMBOL (info, input_bfd, input_section, rel,
				   r_symndx, symtab_hdr, sym_hashes,
				   h, sec, relocation,
				   unresolved_reloc, warned, ignored);
	  name = h->root.root.string;
	  is_func = h->type == STT_FUNC;
	}

      if (sec != NULL && discarded_section (sec))
	RELOC_AGAINST_DISCARDED_SECTION (info, input_bfd, input_section,
					 rel, 1, relend, R_R88_NONE,
					 howto, 0, contents);

      if (bfd_link_relocatable (info))
	continue;

      addend = rel->r_addend;
      /* Debugging information (not loaded) gets a banked symbol's address
	 in the bank window, without a stub.  */
      if (sec != NULL && sec->output_section != NULL
	  && r88_is_bank (sec->output_section)
	  && sec->output_section != input_section->output_section
	  && (input_section->flags & SEC_ALLOC) != 0)
	{
	  /* A reference into a bank from outside it.  */
	  bfd_vma offset = relocation + addend - sec->output_section->vma
			   - sec->output_offset;

	  if (r88_needs_stub (r_type, input_section, sec, is_func))
	    {
	      struct r88_stub *e = r88_find_stub (htab, sec, offset);

	      if (e == NULL)
		{
		  _bfd_error_handler
		    /* xgettext:c-format */
		    (_("%pB(%pA+%#" PRIx64 "): no bank stub for %s"),
		     input_bfd, input_section, (uint64_t) rel->r_offset,
		     name);
		  ok = false;
		  continue;
		}
	      relocation = r88_stub_vma (htab, e);
	      addend = 0;
	    }
	  else if (r_type == R_R88_PCREL8 || r_type == R_R88_16
		   || r_type == R_R88_LO8 || r_type == R_R88_HI8
		   || r_type == R_R88_8)
	    {
	      _bfd_error_handler
		/* xgettext:c-format */
		(_("%pB(%pA+%#" PRIx64 "): %s is in the code bank %s, so it"
		   " can only be %s from that bank"),
		 input_bfd, input_section, (uint64_t) rel->r_offset, name,
		 sec->output_section->name,
		 r_type == R_R88_PCREL8 ? "reached by a relative branch"
					: "addressed (except as a function)");
	      ok = false;
	      continue;
	    }
	}
      else if (r_type == R_R88_PCREL8 && sec != NULL
	       && sec->output_section != NULL
	       && r88_is_bank (input_section->output_section)
	       && sec->output_section != input_section->output_section)
	{
	  _bfd_error_handler
	    /* xgettext:c-format */
	    (_("%pB(%pA+%#" PRIx64 "): a relative branch in the code bank %s"
	       " can't reach %s, outside it"),
	     input_bfd, input_section, (uint64_t) rel->r_offset,
	     input_section->output_section->name, name);
	  ok = false;
	  continue;
	}

      /* DWARF code addresses need unique image addresses for banked code.
	 Data addresses and ordinary relocations continue to use VMAs.  */
      if (r_type == R_R88_32
	  && input_section->name != NULL
	  && (startswith (input_section->name, ".debug_")
	      || strcmp (input_section->name, ".eh_frame") == 0
	      || startswith (input_section->name, ".eh_frame."))
	  && sec != NULL
	  && sec->output_section != NULL
	  && (sec->flags & SEC_CODE) != 0)
	relocation = (relocation - sec->output_section->vma)
		     + sec->output_section->lma;

      switch (r_type)
	{
	case R_R88_PAGE16:
	case R_R88_PAGE_LO8:
	case R_R88_PAGE_HI8:
	  {
	    bfd_vma page;

	    if (!r88_page (info, input_bfd, sec, relocation + addend, &page))
	      {
		ok = false;
		continue;
	      }
	    r = _bfd_relocate_contents (howto, input_bfd, page,
					contents + rel->r_offset);
	  }
	  break;

	default:
	  if (r_type == R_R88_8 || r_type == R_R88_16
	      || r_type == R_R88_CALL16)
	    {
	      /* docs/ELF.md: the value must fit the field as a signed or an
		 unsigned number, which is narrower than BFD's bitfield
		 check (that takes -256 for a byte).  */
	      int32_t v = (int32_t) (relocation + addend);
	      int32_t lo = r_type == R_R88_8 ? -128 : -32768;
	      int32_t hi = r_type == R_R88_8 ? 255 : 65535;

	      if (v < lo || v > hi)
		{
		  r = bfd_reloc_overflow;
		  break;
		}
	    }
	  r = _bfd_final_link_relocate (howto, input_bfd, input_section,
					contents, rel->r_offset, relocation,
					addend);
	  break;
	}

      if (r != bfd_reloc_ok)
	{
	  switch (r)
	    {
	    case bfd_reloc_overflow:
	      (*info->callbacks->reloc_overflow)
		(info, (h ? &h->root : NULL), name, howto->name,
		 (bfd_vma) 0, input_bfd, input_section, rel->r_offset);
	      break;
	    case bfd_reloc_undefined:
	      (*info->callbacks->undefined_symbol)
		(info, name, input_bfd, input_section, rel->r_offset, true);
	      break;
	    case bfd_reloc_outofrange:
	      (*info->callbacks->einfo)
		/* xgettext:c-format */
		(_("%X%P: %pB(%pA+%#" PRIx64 "): relocation out of range\n"),
		 input_bfd, input_section, (uint64_t) rel->r_offset);
	      break;
	    default:
	      (*info->callbacks->einfo)
		/* xgettext:c-format */
		(_("%X%P: %pB(%pA+%#" PRIx64 "): internal error in relocation\n"),
		 input_bfd, input_section, (uint64_t) rel->r_offset);
	      break;
	    }
	}
    }

  return ok;
}

#define is_r88_elf(bfd)						\
  (bfd_get_flavour (bfd) == bfd_target_elf_flavour			\
   && elf_elfheader (bfd)->e_machine == EM_R88)

/* The objects' ISA extension bits are ORed together. Objects must have
   this ABI version, and no bit this ld doesn't know.  */

static bool
r88_elf_merge_private_bfd_data (bfd *ibfd, struct bfd_link_info *info)
{
  bfd *obfd = info->output_bfd;
  flagword flags;
  unsigned int abi;

  /* The output's e_machine isn't set until it is written.  */
  if (!is_r88_elf (ibfd)
      || bfd_get_flavour (obfd) != bfd_target_elf_flavour
      || bfd_get_arch (obfd) != bfd_arch_r88)
    return true;
  flags = elf_elfheader (ibfd)->e_flags;
  abi = (flags & EF_R88_ABI_MASK) >> EF_R88_ABI_SHIFT;
  if (abi != EF_R88_ABI_CURRENT)
    {
      _bfd_error_handler
	/* xgettext:c-format */
	(_("%pB: uses Rocket88 ABI version %u, and this linker knows %u"),
	 ibfd, abi, (unsigned) EF_R88_ABI_CURRENT);
      bfd_set_error (bfd_error_bad_value);
      return false;
    }
  if (flags & EF_R88_RESERVED_MASK)
    {
      _bfd_error_handler
	/* xgettext:c-format */
	(_("%pB: has e_flags %#x, with bits this linker doesn't know"),
	 ibfd, (unsigned) flags);
      bfd_set_error (bfd_error_bad_value);
      return false;
    }
  if (!elf_flags_init (obfd))
    {
      elf_flags_init (obfd) = true;
      elf_elfheader (obfd)->e_flags = elf_elfheader (ibfd)->e_flags;
    }
  else
    elf_elfheader (obfd)->e_flags |= elf_elfheader (ibfd)->e_flags;
  return true;
}

static bool
r88_elf_print_private_bfd_data (bfd *abfd, void *ptr)
{
  FILE *file = (FILE *) ptr;

  _bfd_elf_print_private_bfd_data (abfd, ptr);
  fprintf (file, _("ABI version %u, ISA extensions: %#x\n"),
	   (unsigned) ((elf_elfheader (abfd)->e_flags & EF_R88_ABI_MASK)
		       >> EF_R88_ABI_SHIFT),
	   (unsigned) (elf_elfheader (abfd)->e_flags & EF_R88_ISA_EXT_MASK));
  return true;
}

#define ELF_ARCH		bfd_arch_r88
#define ELF_MACHINE_CODE	EM_R88
#define ELF_TARGET_ID		R88_ELF_DATA
#define ELF_MAXPAGESIZE		1
#define ELF_COMMONPAGESIZE	1

#define TARGET_LITTLE_SYM	r88_elf32_vec
#define TARGET_LITTLE_NAME	"elf32-r88"

#define elf_info_to_howto_rel			NULL
#define elf_info_to_howto			r88_info_to_howto_rela
#define elf_backend_relocate_section		r88_elf_relocate_section
#define elf_backend_can_gc_sections		1
#define elf_backend_rela_normal			1

#define bfd_elf32_bfd_link_hash_table_create	r88_link_hash_table_create
#define bfd_elf32_bfd_reloc_type_lookup		r88_reloc_type_lookup
#define bfd_elf32_bfd_reloc_name_lookup		r88_reloc_name_lookup
#define bfd_elf32_bfd_merge_private_bfd_data	r88_elf_merge_private_bfd_data
#define bfd_elf32_bfd_print_private_bfd_data	r88_elf_print_private_bfd_data

#include "elf32-target.h"
