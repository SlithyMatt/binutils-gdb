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

/* The numbers are defined by docs/ELF.md in
   https://github.com/SlithyMatt/r88-backends.  */

#ifndef _ELF_R88_H
#define _ELF_R88_H

#include "elf/reloc-macros.h"

/* Relocation types.  */
START_RELOC_NUMBERS (elf_r88_reloc_type)
  RELOC_NUMBER (R_R88_NONE, 0)
  RELOC_NUMBER (R_R88_8, 1)
  RELOC_NUMBER (R_R88_16, 2)
  RELOC_NUMBER (R_R88_CALL16, 3)
  RELOC_NUMBER (R_R88_LO8, 4)
  RELOC_NUMBER (R_R88_HI8, 5)
  RELOC_NUMBER (R_R88_PCREL8, 6)
  RELOC_NUMBER (R_R88_32, 7)
  RELOC_NUMBER (R_R88_PAGE16, 8)
  RELOC_NUMBER (R_R88_PAGE_LO8, 9)
  RELOC_NUMBER (R_R88_PAGE_HI8, 10)
END_RELOC_NUMBERS (R_R88_max)

/* e_flags: bits 0-7 are the ISA extensions an object needs, bits 24-31
   the ABI version (0 for ABI and ELF v0), and bits 8-23 are reserved.  */
#define EF_R88_ISA_EXT_MASK	0x000000ff
#define EF_R88_RESERVED_MASK	0x00ffff00
#define EF_R88_ABI_MASK		0xff000000
#define EF_R88_ABI_SHIFT	24
#define EF_R88_ABI_V0		0
#define EF_R88_ABI_CURRENT	EF_R88_ABI_V0

#endif /* _ELF_R88_H */
