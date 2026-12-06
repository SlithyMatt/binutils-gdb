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
      bfd_vma relocation;
      bfd_reloc_status_type r;
      const char *name;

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
	  if (name == NULL || *name == 0)
	    name = bfd_section_name (sec);
	}
      else
	{
	  bool unresolved_reloc, warned, ignored;

	  RELOC_FOR_GLOBAL_SYMBOL (info, input_bfd, input_section, rel,
				   r_symndx, symtab_hdr, sym_hashes,
				   h, sec, relocation,
				   unresolved_reloc, warned, ignored);
	  name = h->root.root.string;
	}

      if (sec != NULL && discarded_section (sec))
	RELOC_AGAINST_DISCARDED_SECTION (info, input_bfd, input_section,
					 rel, 1, relend, R_R88_NONE,
					 howto, 0, contents);

      if (bfd_link_relocatable (info))
	continue;

      switch (r_type)
	{
	case R_R88_PAGE16:
	case R_R88_PAGE_LO8:
	case R_R88_PAGE_HI8:
	  {
	    bfd_vma page;

	    if (!r88_page (info, input_bfd, sec, relocation + rel->r_addend,
			   &page))
	      {
		ok = false;
		continue;
	      }
	    r = _bfd_relocate_contents (howto, input_bfd, page,
					contents + rel->r_offset);
	  }
	  break;

	default:
	  r = _bfd_final_link_relocate (howto, input_bfd, input_section,
					contents, rel->r_offset, relocation,
					rel->r_addend);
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

/* The objects' ISA extension bits are ORed together.  */

static bool
r88_elf_merge_private_bfd_data (bfd *ibfd, struct bfd_link_info *info)
{
  bfd *obfd = info->output_bfd;

  if (!is_r88_elf (ibfd) || !is_r88_elf (obfd))
    return true;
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
  fprintf (file, _("ISA extensions: %#x\n"),
	   (unsigned) (elf_elfheader (abfd)->e_flags & EF_R88_ISA_EXT_MASK));
  return true;
}

#define ELF_ARCH		bfd_arch_r88
#define ELF_MACHINE_CODE	EM_R88
#define ELF_MAXPAGESIZE		1
#define ELF_COMMONPAGESIZE	1

#define TARGET_LITTLE_SYM	r88_elf32_vec
#define TARGET_LITTLE_NAME	"elf32-r88"

#define elf_info_to_howto_rel			NULL
#define elf_info_to_howto			r88_info_to_howto_rela
#define elf_backend_relocate_section		r88_elf_relocate_section
#define elf_backend_can_gc_sections		1
#define elf_backend_rela_normal			1

#define bfd_elf32_bfd_reloc_type_lookup		r88_reloc_type_lookup
#define bfd_elf32_bfd_reloc_name_lookup		r88_reloc_name_lookup
#define bfd_elf32_bfd_merge_private_bfd_data	r88_elf_merge_private_bfd_data
#define bfd_elf32_bfd_print_private_bfd_data	r88_elf_print_private_bfd_data

#include "elf32-target.h"
