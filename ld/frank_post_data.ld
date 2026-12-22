/* frank-cpc: frank-sdk's frank_post_data.ld (after .data and .tdata, loaded
 * from flash with them by crt0): the Z80 interpreter's code in SRAM, on its
 * own, as it is lent to the menus' 640x480 screen while they are shown and
 * loaded again from its copy in flash afterwards (src/frank/cpc_mem.c).
 * SPDX-License-Identifier: GPL-3.0-or-later */
    .emu_text : {
        . = ALIGN(4);
        __emu_text_start__ = .;
        *(.emu_text*)
        . = ALIGN(4);
        __emu_text_end__ = .;
    } > RAM AT> FLASH
    __emu_text_load__ = LOADADDR(.emu_text);
