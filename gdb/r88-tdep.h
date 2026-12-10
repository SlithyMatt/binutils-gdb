/* Target-dependent definitions for Rocket88.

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

#ifndef GDB_R88_TDEP_H
#define GDB_R88_TDEP_H

enum r88_regnum
{
  R88_A_REGNUM = 0,
  R88_B_REGNUM,
  R88_C_REGNUM,
  R88_DD_REGNUM,
  R88_EE_REGNUM,
  R88_SP_REGNUM,
  R88_P_REGNUM,
  R88_PC_REGNUM,
  R88_R0_REGNUM,
  R88_PAGE0_REGNUM = R88_R0_REGNUM + 16,
  R88_NUM_REGS = R88_PAGE0_REGNUM + 8
};

#endif /* GDB_R88_TDEP_H */
