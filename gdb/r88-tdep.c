/* Target-dependent code for Rocket88.

   Copyright (C) 2026 Free Software Foundation, Inc.

   This file is part of GDB.

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 3 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program.  If not, see <http://www.gnu.org/licenses/>.  */

#include "arch-utils.h"
#include "breakpoint.h"
#include "frame.h"
#include "frame-unwind.h"
#include "gdbarch.h"
#include "gdbtypes.h"
#include "inferior.h"
#include "osabi.h"
#include "regcache.h"
#include "symtab.h"
#include "value.h"
#include "dwarf2/frame.h"
#include "r88-tdep.h"
#include <algorithm>

struct r88_gdbarch_tdep : gdbarch_tdep_base
{
};

static const char * const r88_register_names[] =
{
  "a", "b", "c", "dd", "ee", "sp", "p", "pc",
  "r0", "r1", "r2", "r3", "r4", "r5", "r6", "r7",
  "r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15",
  "page0", "page1", "page2", "page3", "page4", "page5", "page6", "page7"
};

constexpr gdb_byte r88_breakpoint_bytes[] = { 0xf4 };
using r88_breakpoint = BP_MANIPULATION (r88_breakpoint_bytes);

static const char *
r88_register_name (struct gdbarch *gdbarch, int regnum)
{
  static_assert (ARRAY_SIZE (r88_register_names) == R88_NUM_REGS);
  return r88_register_names[regnum];
}

static struct type *
r88_register_type (struct gdbarch *gdbarch, int regnum)
{
  if (regnum == R88_A_REGNUM || regnum == R88_B_REGNUM
      || regnum == R88_C_REGNUM || regnum == R88_P_REGNUM)
    return builtin_type (gdbarch)->builtin_uint8;
  if (regnum == R88_PC_REGNUM || regnum == R88_SP_REGNUM
      || (regnum >= R88_DD_REGNUM && regnum < R88_NUM_REGS))
    return builtin_type (gdbarch)->builtin_uint16;
  return builtin_type (gdbarch)->builtin_uint16;
}

static int
r88_dwarf2_reg_to_regnum (struct gdbarch *gdbarch, int dwarf_regnum)
{
  if (dwarf_regnum >= 0 && dwarf_regnum <= R88_PC_REGNUM)
    return dwarf_regnum;
  if (dwarf_regnum >= 16 && dwarf_regnum <= 31)
    return R88_R0_REGNUM + dwarf_regnum - 16;
  return -1;
}

static CORE_ADDR
r88_read_pc (readable_regcache *regcache)
{
  ULONGEST pc, page;
  regcache->cooked_read (R88_PC_REGNUM, &pc);
  regcache->cooked_read (R88_PAGE0_REGNUM + (pc >> 13), &page);
  return page * 0x2000u + (pc & 0x1fffu);
}

static void
r88_write_pc (struct regcache *regcache, CORE_ADDR address)
{
  CORE_ADDR pc = address;
  if (address >= 0x10000)
    {
      regcache_cooked_write_unsigned (regcache, R88_PAGE0_REGNUM + 5,
				      address >> 13);
      pc = 0xa000 + (address & 0x1fff);
    }
  else
    {
      unsigned slot = address >> 13;
      regcache_cooked_write_unsigned (regcache, R88_PAGE0_REGNUM + slot, slot);
    }
  regcache_cooked_write_unsigned (regcache, R88_PC_REGNUM, pc);
}

static CORE_ADDR
r88_unwind_pc (struct gdbarch *gdbarch, const frame_info_ptr &frame)
{
  CORE_ADDR pc = frame_unwind_register_unsigned (frame, R88_PC_REGNUM);
  CORE_ADDR page
    = frame_unwind_register_unsigned (frame,
				      R88_PAGE0_REGNUM + (pc >> 13));
  return page * 0x2000u + (pc & 0x1fffu);
}

static CORE_ADDR
r88_frame_align (struct gdbarch *gdbarch, CORE_ADDR sp)
{
  return sp & ~1;
}

static CORE_ADDR
r88_skip_prologue (struct gdbarch *gdbarch, CORE_ADDR pc)
{
  return skip_prologue_using_sal (gdbarch, pc);
}

static void
r88_this_id (const frame_info_ptr &this_frame, void **this_cache,
	     struct frame_id *this_id)
{
  *this_id = frame_id_build_unavailable_stack (get_frame_pc (this_frame));
}

static struct value *
r88_prev_register (const frame_info_ptr &this_frame, void **this_cache,
		   int regnum)
{
  return frame_unwind_got_register (this_frame, regnum, regnum);
}

static const struct frame_unwind_legacy r88_frame_unwind (
  "r88 frameless",
  NORMAL_FRAME,
  FRAME_UNWIND_ARCH,
  default_frame_unwind_stop_reason,
  r88_this_id,
  r88_prev_register,
  NULL,
  default_frame_sniffer);

static unsigned
r88_return_reg_for_byte (unsigned byte)
{
  if (byte == 0)
    return R88_C_REGNUM;
  if (byte == 1)
    return R88_B_REGNUM;
  if (byte < 4)
    return R88_DD_REGNUM;
  if (byte < 6)
    return R88_EE_REGNUM;
  return R88_R0_REGNUM + (byte - 6) / 2;
}

static enum return_value_convention
r88_return_value (struct gdbarch *gdbarch, struct value *function,
		  struct type *type, struct regcache *regcache,
		  gdb_byte *readbuf, const gdb_byte *writebuf)
{
  unsigned length = type->length ();
  bool aggregate = type->code () == TYPE_CODE_STRUCT
		   || type->code () == TYPE_CODE_UNION
		   || type->code () == TYPE_CODE_ARRAY;
  if (length > 8 || (aggregate && length > 4))
    return RETURN_VALUE_STRUCT_CONVENTION;
  if (length == 1)
    {
      if (readbuf)
	regcache->cooked_read (R88_A_REGNUM, readbuf);
      if (writebuf)
	regcache->cooked_write (R88_A_REGNUM, writebuf);
      return RETURN_VALUE_REGISTER_CONVENTION;
    }

  for (unsigned byte = 0; byte < length; )
    {
      unsigned reg = r88_return_reg_for_byte (byte);
      unsigned reg_offset = byte == 0 || byte == 1 ? 0
			    : byte < 4 ? byte - 2
			    : byte < 6 ? byte - 4
			    : (byte - 6) % 2;
      unsigned chunk = (byte < 2) ? 1 : std::min (2u - reg_offset,
						 length - byte);
      ULONGEST value = 0;
      if (readbuf)
	{
	  regcache_cooked_read_unsigned (regcache, reg, &value);
	  for (unsigned i = 0; i < chunk; i++)
	    readbuf[byte + i] = (gdb_byte)(value >> (8 * (reg_offset + i)));
	}
      if (writebuf)
	{
	  if (chunk < 2 || reg_offset != 0)
	    regcache_cooked_read_unsigned (regcache, reg, &value);
	  for (unsigned i = 0; i < chunk; i++)
	    {
	      ULONGEST mask = (ULONGEST)0xff << (8 * (reg_offset + i));
	      value = (value & ~mask)
		      | ((ULONGEST)writebuf[byte + i] << (8 * (reg_offset + i)));
	    }
	  regcache_cooked_write_unsigned (regcache, reg, value);
	}
      byte += chunk;
    }
  return RETURN_VALUE_REGISTER_CONVENTION;
}

static struct gdbarch *
r88_gdbarch_init (struct gdbarch_info info, struct gdbarch_list *arches)
{
  arches = gdbarch_list_lookup_by_info (arches, &info);
  if (arches)
    return arches->gdbarch;

  gdbarch *gdbarch
    = gdbarch_alloc (&info, gdbarch_tdep_up (new r88_gdbarch_tdep));
  set_gdbarch_num_regs (gdbarch, R88_NUM_REGS);
  set_gdbarch_sp_regnum (gdbarch, R88_SP_REGNUM);
  set_gdbarch_pc_regnum (gdbarch, R88_PC_REGNUM);
  set_gdbarch_register_name (gdbarch, r88_register_name);
  set_gdbarch_register_type (gdbarch, r88_register_type);
  set_gdbarch_dwarf2_reg_to_regnum (gdbarch, r88_dwarf2_reg_to_regnum);
  set_gdbarch_dwarf2_addr_size (gdbarch, 4);
  set_gdbarch_read_pc (gdbarch, r88_read_pc);
  set_gdbarch_write_pc (gdbarch, r88_write_pc);
  set_gdbarch_unwind_pc (gdbarch, r88_unwind_pc);
  set_gdbarch_breakpoint_kind_from_pc (gdbarch,
				       r88_breakpoint::kind_from_pc);
  set_gdbarch_sw_breakpoint_from_kind (gdbarch,
				       r88_breakpoint::bp_from_kind);
  set_gdbarch_frame_align (gdbarch, r88_frame_align);
  set_gdbarch_skip_prologue (gdbarch, r88_skip_prologue);
  set_gdbarch_return_value (gdbarch, r88_return_value);
  set_gdbarch_inner_than (gdbarch, core_addr_lessthan);
  dwarf2_append_unwinders (gdbarch);
  frame_unwind_append_unwinder (gdbarch, &r88_frame_unwind);

  set_gdbarch_char_signed (gdbarch, false);
  set_gdbarch_short_bit (gdbarch, 16);
  set_gdbarch_int_bit (gdbarch, 16);
  set_gdbarch_long_bit (gdbarch, 32);
  set_gdbarch_long_long_bit (gdbarch, 64);
  set_gdbarch_float_bit (gdbarch, 32);
  set_gdbarch_double_bit (gdbarch, 64);
  set_gdbarch_long_double_bit (gdbarch, 64);
  set_gdbarch_wchar_bit (gdbarch, 16);
  set_gdbarch_ptr_bit (gdbarch, 16);
  set_gdbarch_addr_bit (gdbarch, 32);
  gdbarch_init_osabi (info, gdbarch);
  return gdbarch;
}

INIT_GDB_FILE (r88_tdep)
{
  gdbarch_register (bfd_arch_r88, r88_gdbarch_init);
}
