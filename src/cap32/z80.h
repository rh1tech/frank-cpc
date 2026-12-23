/* Caprice32 - Amstrad CPC Emulator
   (c) Copyright 1997-2004 Ulrich Doewich

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 2 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program; if not, write to the Free Software
   Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
*/

#ifndef Z80_H
#define Z80_H

#include "types.h"
#include "crtc.h"

// A pair of register really only needs a word (16 bits).
// So in practice, b.h2, b.h3 and w.h should never be used (there's an
// exception in psg.cpp which uses the same structure for other purposes).
// However, using 32 bits allow to easily implement addition: we can just do the
// addition and handle the overflow after.
typedef union {
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
   struct { byte h3, h2, h, l; } b;
   struct { word h, l; } w;
#else
   struct { byte l, h, h2, h3; } b;
   struct { word l, h; } w;
#endif
   dword d;
}  reg_pair;

#define Sflag  0x80 // sign flag
#define Zflag  0x40 // zero flag
#define Hflag  0x10 // halfcarry flag
#define Pflag  0x04 // parity flag
#define Vflag  0x04 // overflow flag
#define Nflag  0x02 // negative flag
#define Cflag  0x01 // carry flag
#define Xflags 0x28 // bit 5 & 3 flags
#define X1flag 0x20 // bit 5 - unused flag
#define X2flag 0x28 // bit 3 - unused flag

struct t_z80regs {
   reg_pair AF, BC, DE, HL, PC, SP, AFx, BCx, DEx, HLx, IX, IY;
   byte I, R, Rb7, IFF1, IFF2, IM, HALT, EI_issued, int_pending;
};


#define EC_BREAKPOINT      10
#define EC_TRACE           20
#define EC_FRAME_COMPLETE  30
#define EC_CYCLE_COUNT     40
#define EC_SOUND_BUFFER    50


byte z80_read_mem(word addr);
void z80_write_mem(word addr, byte val);
void z80_invalidate_read_cache();
void z80_sync_ram_shadow();  /* copy lower 64KB PSRAM → SRAM shadow */
#ifdef CPC_Z80_CORE          /* z80-core (z80_cpc.cpp) instead of z80.cpp */
void z80_sync_ram_back();    /* ... and back: PSRAM is behind the shadow, before it is saved */
void z80_regs_store();       /* the registers to `z80`, before they are looked at */
void z80_regs_load();        /* and from it, after they are changed */
#else
#define z80_sync_ram_back() ((void)0)
#define z80_regs_store() ((void)0)
#define z80_regs_load() ((void)0)
#endif

// TODO: put declaration or definition of these two methods somewhere else !!!
byte z80_IN_handler(reg_pair port); // not provided by Z80.c
void z80_OUT_handler(reg_pair port, byte val); // not provided by Z80.c

void z80_reset();
void z80_init_tables();

int z80_execute();

// z80_execute_instruction is static inline in z80.cpp — no extern declaration needed

// Handle prefixed bits instructions.
void z80_execute_pfx_cb_instruction();

// Handle prefixed IX instructions.
void z80_execute_pfx_dd_instruction();

// Handle prefixed IX bit instructions.
void z80_execute_pfx_ddcb_instruction();

// Handle prefixed extended instructions.
void z80_execute_pfx_ed_instruction();

// Handle prefixed IY instructions.
void z80_execute_pfx_fd_instruction();

// Handle prefixed IY bit instructions.
void z80_execute_pfx_fdcb_instruction();

#endif
