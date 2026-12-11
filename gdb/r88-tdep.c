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
#include "gdbcore.h"
#include "gdbtypes.h"
#include "inferior.h"
#include "minsyms.h"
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

/* Calls into code banks go through the stubs ld makes in .bank_stubs (see
   bfd/elf32-r88.c, which fixes their code), and they have no call-frame
   information.  A stub keeps its state in four bytes below its return
   address, F0 to F3, so that its CFA is F0 + 6:

     F0-F1  the page that was in the code window, which the caller needs back
     F2-F3  unused, until __r88_bank_ret makes F0-F3 an RTI frame.

   __r88_bank_ret is jumped to, so it runs in the stub's frame;
   __r88_bank_save is called, with its CFA at F0.  */

/* The MMU slot that is the code window.  */
constexpr int R88_WINDOW_REGNUM = R88_PAGE0_REGNUM + 5;

struct r88_stub_cache
{
  /* SP before the call.  The return address is at CFA - 2.  */
  CORE_ADDR cfa;

  /* Where the stub's code starts, for the frame's ID.  */
  CORE_ADDR func;

  /* Where the caller's window page is saved, or 0 if it is still (or
     already) in the MMU.  */
  CORE_ADDR page;
};

/* If PC is in the bank stubs' code, how far SP is below the CFA there
   (with FUNC, where the stub or the routine starts, and PAGE, where the
   caller's window page is, relative to the CFA, or 1 if it is in the MMU).
   Otherwise 0.  */

static int
r88_stub_depth (CORE_ADDR pc, CORE_ADDR *func, int *page)
{
  bound_minimal_symbol sym = lookup_minimal_symbol_by_pc (pc);
  if (sym.minsym == nullptr)
    return 0;

  const char *name = sym.minsym->linkage_name ();
  *func = sym.value_address ();
  *page = 1;
  CORE_ADDR off = pc - *func;

  if (startswith (name, "__bank_stub_") && off < 15)
    {
      /* php x4; jsr __r88_bank_save; .2byte page; jsr target; jmp ret.  At
	 7, in __r88_bank_save, that frame knows where the page is.  */
      if (off >= 9)
	*page = -6;
      return 2 + std::min<int> (off, 4);
    }
  if (strcmp (name, "__r88_bank_save") == 0 && off < 49)
    {
      /* pha; phb; phc; ...; plc; plb; pla; rts.  F0-F1 are set from 18.  */
      if (off >= 18)
	*page = 0;
      if (off >= 46)
	return 2 + (48 - off);
      return 2 + std::min<int> (off, 3);
    }
  if (strcmp (name, "__r88_bank_ret") == 0 && off < 31)
    {
      /* php; pha; phb; phc; ... the page is back at 18 ...; then
	 pla; sta (bc); inc bc, four times (no last inc); rti.  */
      if (off < 18)
	*page = -6;
      if (off >= 20)
	return 10 - std::min<int> ((off - 20) / 3 + 1, 4);
      return 6 + std::min<int> (off, 4);
    }
  return 0;
}

static int
r88_stub_sniffer (const struct frame_unwind *self,
		  const frame_info_ptr &this_frame, void **this_cache)
{
  CORE_ADDR func;
  int page;
  int depth = r88_stub_depth (get_frame_pc (this_frame), &func, &page);
  if (depth == 0)
    return 0;

  r88_stub_cache *cache = frame_obstack_zalloc<r88_stub_cache> ();
  cache->cfa = (get_frame_register_unsigned (this_frame, R88_SP_REGNUM)
		+ depth);
  cache->func = func;
  if (page <= 0)
    cache->page = cache->cfa + page;
  *this_cache = cache;
  return 1;
}

static void
r88_stub_this_id (const frame_info_ptr &this_frame, void **this_cache,
		  struct frame_id *this_id)
{
  r88_stub_cache *cache = (r88_stub_cache *) *this_cache;
  *this_id = frame_id_build (cache->cfa, cache->func);
}

static struct value *
r88_stub_prev_register (const frame_info_ptr &this_frame, void **this_cache,
			int regnum)
{
  r88_stub_cache *cache = (r88_stub_cache *) *this_cache;
  if (regnum == R88_SP_REGNUM)
    return frame_unwind_got_constant (this_frame, regnum, cache->cfa);
  if (regnum == R88_PC_REGNUM)
    return frame_unwind_got_memory (this_frame, regnum, cache->cfa - 2);
  if (regnum == R88_WINDOW_REGNUM && cache->page != 0)
    return frame_unwind_got_memory (this_frame, regnum, cache->page);
  return frame_unwind_got_register (this_frame, regnum, regnum);
}

/* If PC is in a bank stub, or in __r88_bank_ret, on the way back from the
   banked function.  */

static bool
r88_in_stub_return (struct gdbarch *gdbarch, CORE_ADDR pc, const char *name)
{
  CORE_ADDR func;
  int page;
  if (r88_stub_depth (pc, &func, &page) == 0)
    return false;
  name = lookup_minimal_symbol_by_pc (pc).minsym->linkage_name ();
  return (strcmp (name, "__r88_bank_ret") == 0
	  || (startswith (name, "__bank_stub_") && pc - func >= 12));
}

/* Where a bank stub leads, for "step": the function it calls, past its
   prologue, or on the way back its caller.  0 if PC isn't in a stub.  */

static CORE_ADDR
r88_skip_trampoline_code (const frame_info_ptr &frame, CORE_ADDR pc)
{
  struct gdbarch *gdbarch = get_frame_arch (frame);
  CORE_ADDR func;
  int page;
  if (r88_stub_depth (pc, &func, &page) == 0)
    return 0;
  if (r88_in_stub_return (gdbarch, pc, nullptr))
    return frame_unwind_caller_pc (frame);

  const char *name = lookup_minimal_symbol_by_pc (pc).minsym->linkage_name ();
  if (!startswith (name, "__bank_stub_"))
    return 0;
  CORE_ADDR target_page
    = read_memory_unsigned_integer (func + 7, 2, BFD_ENDIAN_LITTLE);
  CORE_ADDR target
    = read_memory_unsigned_integer (func + 10, 2, BFD_ENDIAN_LITTLE);
  target = target_page * 0x2000u + (target & 0x1fffu);
  return gdbarch_skip_prologue_noexcept (gdbarch, target);
}

static const struct frame_unwind_legacy r88_stub_unwind (
  "r88 bank stub",
  NORMAL_FRAME,
  FRAME_UNWIND_ARCH,
  default_frame_unwind_stop_reason,
  r88_stub_this_id,
  r88_stub_prev_register,
  NULL,
  r88_stub_sniffer);

/* A function with no call-frame information, such as the SDK's and the
   runtime's assembly routines, stopped at its first instruction: the return
   address is the last thing pushed.  That is all that "next" and "step" need
   to see that they have entered a call.  */

static int
r88_entry_sniffer (const struct frame_unwind *self,
		   const frame_info_ptr &this_frame, void **this_cache)
{
  if (frame_relative_level (this_frame) != 0)
    return 0;

  CORE_ADDR pc = get_frame_pc (this_frame);
  bound_minimal_symbol sym = lookup_minimal_symbol_by_pc (pc);
  if (sym.minsym == nullptr || sym.value_address () != pc)
    return 0;

  r88_stub_cache *cache = frame_obstack_zalloc<r88_stub_cache> ();
  cache->cfa = get_frame_register_unsigned (this_frame, R88_SP_REGNUM) + 2;
  cache->func = pc;
  *this_cache = cache;
  return 1;
}

static const struct frame_unwind_legacy r88_entry_unwind (
  "r88 function entry",
  NORMAL_FRAME,
  FRAME_UNWIND_ARCH,
  default_frame_unwind_stop_reason,
  r88_stub_this_id,
  r88_stub_prev_register,
  NULL,
  r88_entry_sniffer);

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
  set_gdbarch_skip_trampoline_code (gdbarch, r88_skip_trampoline_code);
  set_gdbarch_in_solib_return_trampoline (gdbarch, r88_in_stub_return);
  frame_unwind_append_unwinder (gdbarch, &r88_stub_unwind);
  dwarf2_append_unwinders (gdbarch);
  frame_unwind_append_unwinder (gdbarch, &r88_entry_unwind);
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
