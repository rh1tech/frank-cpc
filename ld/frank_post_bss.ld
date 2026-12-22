/* frank-cpc: frank-sdk's frank_post_bss.ld (after .bss): the emulator's big
 * arrays (the two frames, the RAM's shadow, the ROMs) in one stretch, NOLOAD and
 * zeroed by cpc_mem_init(), padded to what the menus' 640x480 screen still
 * needs past the Z80's code (src/frank/cpc_mem.c).
 * SPDX-License-Identifier: GPL-3.0-or-later */
    .emu_bss (NOLOAD) : {
        . = ALIGN(4);
        __emu_bss_start__ = .;
        *(.emu_bss*)
        . = MAX(., __emu_bss_start__ + (480 - (__emu_text_end__ - __emu_text_start__) / 640) * 640);
        . = ALIGN(4);
        __emu_bss_end__ = .;
    } > RAM
    ASSERT((__emu_bss_end__ - __emu_bss_start__) / 640 + (__emu_text_end__ - __emu_text_start__) / 640 >= 480,
        "frank-cpc: the emulator's arrays and the Z80's code hold less than the menus' 640x480 screen")
