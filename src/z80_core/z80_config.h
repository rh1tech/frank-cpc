/*
 * frank-cpc: z80-core's options (Z80_CONFIG_H; the assembler reads it too)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef CPC_Z80_CONFIG_H
#define CPC_Z80_CONFIG_H

#define Z80_PAGE_SHIFT  14              /* the Gate Array's four banks */
#define Z80_PAGE_HOLES  1
#define Z80_PAGE_TABLE  cpc_z80_rpage
#define Z80_READ_TABLE  cpc_z80_rpage
#define Z80_WRITE_TABLE cpc_z80_wpage
#define Z80_LIVE        1
#define Z80_ALIGN4      2               /* the CPC's timing */
#define Z80_READ        cpc_z80_read
#define Z80_FETCH       cpc_z80_read
#define Z80_OPERAND     cpc_z80_read
#define Z80_WRITE       cpc_z80_write
#define Z80_IN          cpc_z80_in
#define Z80_OUT         cpc_z80_out
#define Z80_IFF         cpc_z80_iff
#define Z80_ACCEPT      cpc_z80_accept
/* with the rest of the emulator that is lent to the menus (src/frank/cpc_mem.c) */
#define Z80_ASM_SECTION .emu_text.z80
#define Z80_FAST        __attribute__((section(".emu_text.z80c")))

#endif
