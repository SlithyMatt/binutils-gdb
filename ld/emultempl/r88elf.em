# This shell script emits C code -*- C -*-
# to keep track of the machine type of Rocket88 objects.
#   Copyright (C) 2026 Free Software Foundation, Inc.
#
# This file is part of the GNU Binutils.
#
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program; if not, write to the Free Software
# Foundation, Inc., 51 Franklin Street - Fifth Floor, Boston,
# MA 02110-1301, USA.

# Bank stubs: ld makes the stubs that calls into code banks go through
# (bfd/elf32-r88.c) in an input section .bank_stubs, which the board's
# linker script places in the main code bank.

fragment <<EOF

#include "elf32-r88.h"

static lang_input_statement_type *stub_file;
static asection *r88_stub_section;

/* Make a fake input file to hold .bank_stubs.  */

static void
r88_elf_create_output_section_statements (void)
{
  flagword flags;

  stub_file = lang_add_input_file ("linker stubs",
				   lang_input_file_is_fake_enum, NULL);
  stub_file->the_bfd = bfd_create ("linker stubs", link_info.output_bfd);
  if (stub_file->the_bfd == NULL
      || !bfd_set_arch_mach (stub_file->the_bfd,
			     bfd_get_arch (link_info.output_bfd),
			     bfd_get_mach (link_info.output_bfd)))
    {
      einfo (_("%X%P: can not create stub BFD: %E\n"));
      return;
    }
  stub_file->the_bfd->flags |= BFD_LINKER_CREATED;
  flags = (SEC_ALLOC | SEC_LOAD | SEC_READONLY | SEC_CODE
	   | SEC_HAS_CONTENTS | SEC_IN_MEMORY | SEC_KEEP);
  r88_stub_section = bfd_make_section_anyway_with_flags (stub_file->the_bfd,
							 ".bank_stubs", flags);
  if (r88_stub_section == NULL)
    {
      einfo (_("%X%P: can not make stub section: %E\n"));
      return;
    }
  ldlang_add_file (stub_file);
}

/* Input sections are in their output sections now, so it is known which
   references go into a bank from outside it.  */

static void
r88_elf_before_allocation (void)
{
  gld${EMULATION_NAME}_before_allocation ();
  if (r88_stub_section != NULL
      && !bfd_link_relocatable (&link_info)
      && !elf32_r88_size_stubs (link_info.output_bfd, &link_info,
				r88_stub_section))
    einfo (_("%X%P: can not size bank stubs: %E\n"));
}

/* Addresses and the script's symbols are final now.  */

static void
r88_elf_finish (void)
{
  if (!bfd_link_relocatable (&link_info)
      && !elf32_r88_build_stubs (&link_info))
    einfo (_("%X%P: can not build bank stubs: %E\n"));
  ldelf_finish ();
}

EOF

LDEMUL_CREATE_OUTPUT_SECTION_STATEMENTS=r88_elf_create_output_section_statements
LDEMUL_BEFORE_ALLOCATION=r88_elf_before_allocation
LDEMUL_FINISH=r88_elf_finish
