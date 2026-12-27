#
# frank-cpc — Amstrad CPC 464 / 664 / 6128 emulator (Caprice32) for RP2350, on frank-sdk
#
# Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
# https://github.com/rh1tech/frank-cpc
# SPDX-License-Identifier: GPL-3.0-or-later
#
# ./build.sh [BOARD] [hid] [cmake options]
#
# The boards are frank-sdk's with a picture: M1 M2 PB NA NB FZ FN Z0 OP AF OL
# (TW is unstable in frank-sdk, -DFRANK_ALLOW_UNSTABLE=ON to build it). The
# emulation core is Caprice32's (src/cap32, with the cpc4x adapter and the
# SPS IPF decoder); the board code is frank-sdk's (the frank-sdk submodule):
# clocks, PSRAM, the console, recovery, the microSD, USB, PS/2, NES pads,
# HDMI, VGA, composite and the sound outputs. PSRAM is needed: the CPC's RAM
# and the media live there.
#
cmake_minimum_required(VERSION 3.19)

set(CPC_BOARDS M1 M2 PB NA NB FZ FN Z0 OP TW AF OL)
set(FRANK_BOARD "M2" CACHE STRING "Board: ${CPC_BOARDS}")
string(TOUPPER "${FRANK_BOARD}" FRANK_BOARD)
if(FRANK_BOARD STREQUAL "NX")   # FRANK Next rev A, before rev B came
    set(FRANK_BOARD NA CACHE STRING "Board: ${CPC_BOARDS}" FORCE)
endif()
if(FRANK_BOARD STREQUAL "PC")   # Olimex PICO-PC: frank-sdk's OP since PC went to another board
    set(FRANK_BOARD OP CACHE STRING "Board: ${CPC_BOARDS}" FORCE)
endif()
if(NOT FRANK_BOARD IN_LIST CPC_BOARDS)
    message(FATAL_ERROR "frank-cpc: FRANK_BOARD must be one of ${CPC_BOARDS}")
endif()

# The USB ports (frank-c64's). Where the native port is the only USB host
# (M1, M2, PB, OP, NA, NB, TW, OL) it stays the keyboard/gamepad host: no console
# on M1/M2/PB/OP (their UART pins are the PS/2 mouse's), the UART on NA/NB/TW/OL.
# A bench build takes -DFRANK_CONSOLE=usb (build.sh's default): the native
# port is then the console, PS/2 and NES pads the input. Z0, FN, FZ, AF keep
# the SDK's choice.
if(NOT DEFINED FRANK_CONSOLE)
    if(FRANK_BOARD MATCHES "^(M1|M2|PB|OP)$")
        set(FRANK_CONSOLE none CACHE STRING "Console: usb, uart or none")
    elseif(FRANK_BOARD MATCHES "^(NA|NB|TW|OL)$")
        set(FRANK_CONSOLE uart CACHE STRING "Console: usb, uart or none")
    endif()
endif()
if(NOT DEFINED FRANK_USB_HOST AND FRANK_BOARD MATCHES "^(M1|M2|PB|OP|NA|NB|TW|OL)$")
    if(FRANK_CONSOLE STREQUAL "usb")
        set(FRANK_USB_HOST none CACHE STRING "USB host: native, pio or none")
    else()
        set(FRANK_USB_HOST native CACHE STRING "USB host: native, pio or none")
    endif()
endif()

if(NOT FRANK_SDK)
    set(FRANK_SDK ${CMAKE_CURRENT_LIST_DIR}/frank-sdk)
endif()
include(${FRANK_SDK}/cmake/board.cmake)
if(FRANK_BOARD_VIDEO_BACKEND STREQUAL "")
    message(FATAL_ERROR "frank-cpc: ${FRANK_BOARD} has no video output")
endif()

# The video output (frank-sdk FRANK_VIDEO_OUT): HDMI everywhere, VGA on M1,
# M2, PB and OP, composite PAL on M2, the one-pin composite (cvbs) on PB.
set(FRANK_VIDEO_OUT "hdmi" CACHE STRING "Video output: hdmi, vga, composite or cvbs")
if(FRANK_VIDEO_OUT STREQUAL "vga" AND NOT FRANK_BOARD MATCHES "^(M1|M2|PB|OP)$")
    message(FATAL_ERROR "frank-cpc: VGA is on M1, M2, PB and OP")
endif()
if(FRANK_VIDEO_OUT STREQUAL "cvbs" AND NOT FRANK_BOARD STREQUAL "PB")
    message(FATAL_ERROR "frank-cpc: the one-pin composite (cvbs) is on PB")
endif()
if(FRANK_VIDEO_OUT STREQUAL "composite" AND NOT FRANK_BOARD STREQUAL "M2")
    message(FATAL_ERROR "frank-cpc: composite is on M2")
endif()

# The clock: 504 MHz, at least 378 (every 640x480 output wants a multiple of
# 126). 378 is a setting (F12), not an image.
# Composite runs at 504 only (frank-sdk gotchas/composite-504-only).
set(CPC_MHZ "504" CACHE STRING "clk_sys in MHz: 378 or 504")
if(FRANK_VIDEO_OUT STREQUAL "composite" AND CPC_MHZ LESS 504)
    message(STATUS "frank-cpc: composite runs at 504 MHz")
    set(CPC_MHZ 504)
endif()
if(FRANK_VIDEO_OUT STREQUAL "cvbs")
    # 315 exact; 444 and 501 within 1.1 kHz on the subcarrier (frank-sdk cvbs.c)
    set(CPC_MHZ 501)
    set(FRANK_CPU_MHZ ${CPC_MHZ})   # or frank-sdk sets its own 315
endif()
if(FRANK_BOARD STREQUAL "TW" AND CPC_MHZ GREATER 378)
    set(CPC_MHZ 378)
endif()
if(CPC_MHZ GREATER_EQUAL 500)   # 504, and the one-pin composite's 501
    set(CPC_VREG VREG_VOLTAGE_1_65)
else()
    set(CPC_VREG VREG_VOLTAGE_1_50)
endif()

# the image's name: <board>_frank-cpc_<output>_<MHz>.uf2 (vgapio: VGA on
# PIO; dvi: frank-sdk's murm, plain DVI over PIO)
set(CPC_OUT_NAME ${FRANK_VIDEO_OUT})
if(FRANK_VIDEO_OUT STREQUAL "vga" AND FRANK_VGA_BACKEND STREQUAL "pio")
    set(CPC_OUT_NAME vgapio)
endif()
if(FRANK_VIDEO_OUT STREQUAL "hdmi" AND FRANK_HDMI_BACKEND STREQUAL "murm")
    set(CPC_OUT_NAME dvi)
endif()
set(CPC_IMAGE frank-cpc_${CPC_OUT_NAME}_${CPC_MHZ})

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

include(${FRANK_SDK}/pico_sdk_import.cmake)
project(frank-cpc C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

# version.txt holds "MAJOR MINOR" (release.sh writes it): "2 0" is 2.00
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_LIST_DIR}/version.txt)
file(READ "${CMAKE_CURRENT_LIST_DIR}/version.txt" CPC_VERSION_RAW)
string(STRIP "${CPC_VERSION_RAW}" CPC_VERSION_RAW)
string(REGEX REPLACE "[ \t.]+" ";" CPC_VERSION_PARTS "${CPC_VERSION_RAW}")
list(GET CPC_VERSION_PARTS 0 CPC_VERSION_MAJOR)
list(GET CPC_VERSION_PARTS 1 CPC_VERSION_MINOR)
math(EXPR CPC_VERSION_MINOR "${CPC_VERSION_MINOR}")
if(CPC_VERSION_MINOR LESS 10)
    set(CPC_VERSION "${CPC_VERSION_MAJOR}.0${CPC_VERSION_MINOR}")
else()
    set(CPC_VERSION "${CPC_VERSION_MAJOR}.${CPC_VERSION_MINOR}")
endif()
message(STATUS "frank-cpc ${CPC_VERSION}: ${FRANK_BOARD} (${FRANK_BOARD_NAME}), ${FRANK_VIDEO_OUT}, ${CPC_MHZ} MHz, console ${FRANK_CONSOLE}")

# a failed allocation returns NULL (the engine checks), no panic nobody sees
add_compile_definitions(PICO_MALLOC_PANIC=0)

pico_sdk_init()
add_subdirectory(${FRANK_SDK} frank-sdk)

# ── the emulation: Caprice32, the cpc4x adapter, the media ───────────────────
# the Z80: z80-core in assembly (src/z80_core), or Caprice32's own
# IPF discs need the SPS Decoder Library (src/capsimg), which is for non-commercial use only: that does
# not go with Caprice32's GPL, so firmware with it is for yourself, not to give to others
option(CPC_IPF "IPF disc images (not for distribution)" OFF)
if(CPC_IPF)
    set(CPC_IPF_SRC src/cpc_ipf.cpp src/cpc_ipf_io.c)
endif()

set(CPC_Z80 "CORE" CACHE STRING "Z80: CORE or CAP32")
if(CPC_Z80 STREQUAL "CORE")
    set(CPC_Z80_SRC src/cap32/z80_cpc.cpp src/z80_core/z80_core.c src/z80_core/z80_run_m33.S)
else()
    set(CPC_Z80_SRC src/cap32/z80.cpp)
endif()
set(CAP32_ENGINE
    ${CPC_Z80_SRC}
    src/cap32/cap32.cpp
    src/cap32/crtc.cpp
    src/cap32/psg.cpp
    src/cap32/fdc.cpp
    src/cap32/disk.cpp
    src/cap32/tape.cpp
    src/cap32/tape_fastload.cpp
    src/cap32/asic.cpp
    src/cpc_adapter.cpp
    src/cpc_cartridge.cpp
    src/cpc_dandanator.cpp
    ${CPC_IPF_SRC}
)

# capsimg (CAPS/IPF disc images)
if(CPC_IPF)
set(CAPSIMG_SOURCES
    src/capsimg/Core/BitBuffer.cpp
    src/capsimg/Core/BaseFile.cpp
    src/capsimg/Core/CRC.cpp
    src/capsimg/Core/DiskFile.cpp
    src/capsimg/Core/MemoryFile.cpp
    src/capsimg/Codec/CTRawCodec.cpp
    src/capsimg/Codec/CTRawCodecDecompressor.cpp
    src/capsimg/Codec/DiskEncoding.cpp
    src/capsimg/CAPSImg/CAPSImg.cpp
    src/capsimg/CAPSImg/CapsAPI.cpp
    src/capsimg/CAPSImg/CapsFile.cpp
    src/capsimg/CAPSImg/CapsFDCEmulator.cpp
    src/capsimg/CAPSImg/CapsFormatMFM.cpp
    src/capsimg/CAPSImg/CapsImage.cpp
    src/capsimg/CAPSImg/CapsImageStd.cpp
    src/capsimg/CAPSImg/CapsLoader.cpp
    src/capsimg/CAPSImg/DiskImage.cpp
    src/capsimg/CAPSImg/DiskImageFactory.cpp
    src/capsimg/CAPSImg/StreamCueImage.cpp
    src/capsimg/CAPSImg/StreamImage.cpp
    src/capsimg/CAPSImg/stdafx.cpp
)
endif()

# ── the frank port layer, on frank-sdk ───────────────────────────────────────
set(PICO_PORT
    src/frank/main.c            # boot, console, the frame loop
    src/frank/cpc_video.c       # the CPC's framebuffers and palette on frank-sdk's video output
    src/frank/cpc_audio.c       # the AY -> frank_audio, the pacing
    src/frank/cpc_input.c       # keyboards and pads -> the CPC's matrix, hotkeys, typing
    src/frank/cpc_media.c       # discs, tapes, cartridges, snapshots from the SD card
    src/frank/cpc_settings.c    # settings, cpc.ini, the clocks guard
    # the menus (src/ui/, frank-build's, frank-idtech1's and frank-c64's, in
    # the CPC's look): the welcome screen, the file browser, the menu over the
    # paused CPC, the settings; their screen the emulator's SRAM (cpc_mem.c)
    src/frank/cpc_mem.c
    src/frank/cpc_ui.c
    src/frank/ui_hal_pico.c
    src/ui/gfx.c
    src/ui/palette.c
    src/ui/fonts.c
    src/ui/pixfont.c
    src/ui/theme.c
    src/ui/ui_core.c
    src/ui/cpcinfo.c
    src/ui/browser_view.c
    src/ui/browser.c
    src/ui/settings_ui.c
    src/ui/ingame.c
    src/ui/welcome.c
)

add_executable(frank-cpc ${CAP32_ENGINE} ${CAPSIMG_SOURCES} ${PICO_PORT})
if(CPC_IPF)
    target_compile_definitions(frank-cpc PRIVATE CPC_IPF=1)
endif()
if(CPC_Z80 STREQUAL "CORE")
    target_include_directories(frank-cpc PRIVATE src/z80_core)
    target_compile_definitions(frank-cpc PRIVATE CPC_Z80_CORE=1 Z80_CONFIG_H="z80_config.h")
endif()

# the CRT look: frank-sdk's, on HSTX HDMI only; not on FZ and AF, whose
# PIO-USB takes the SRAM its tables would
set(CPC_CRT 0)
if(FRANK_VIDEO_OUT STREQUAL "hdmi" AND NOT FRANK_HDMI_BACKEND MATCHES "pio|murm" AND NOT FRANK_BOARD_VIDEO_BACKEND STREQUAL "pio"
   AND NOT FRANK_BOARD MATCHES "^(FZ|AF)$")
    set(CPC_CRT 1)
endif()

target_include_directories(frank-cpc PRIVATE
    src
    src/cap32
    src/frank
    src/ui
    src/capsimg/Core
    src/capsimg/CAPSImg
    src/capsimg/Codec
    src/capsimg/LibIPF
    src/capsimg/Device
)

target_compile_definitions(frank-cpc PRIVATE
    FRANK_CPU_MHZ=${CPC_MHZ}
    FRANK_VREG=${CPC_VREG}
    CPC_VERSION="${CPC_VERSION}"
    CPC_BOARD_ID="${FRANK_BOARD}"
    CPC_BOARD_NAME="${FRANK_BOARD_NAME}"
    PICO_BUILD=1
    PICO_ON_DEVICE=1
    LSB_FIRST=1
    # the sound rings: the PSG hands over 1024 frames (23 ms) at a time
    FRANK_AUDIO_RING=4096
    FRANK_HDMI_AUDIO_RING=4096
    # the menus are 640x480 (frank-sdk's line buffers that wide, no wider);
    # the CRT look on HSTX HDMI (7 KB of tables)
    FRANK_VIDEO_MAX_W=640
    FRANK_VIDEO_CRT=${CPC_CRT}
    FRANK_CONSOLE_LINE=256
    # core 1 runs only the video output's interrupt (~C core1~: 188 bytes used on M2)
    FRANK_CORE1_STACK=4096
)

target_compile_options(frank-cpc PRIVATE
    -O2
    -ffunction-sections -fdata-sections
    -fno-strict-aliasing
    -Wno-unused-parameter
    -Wno-unused-variable
    -Wno-unused-function
    -Wno-unused-but-set-variable
    -Wno-sign-compare
    -Wno-missing-braces
    -Wno-implicit-fallthrough
    -Wno-pointer-sign
    -Wno-incompatible-pointer-types
)

# the hot engine files: the Z80, the CRTC and its renderer, the PSG
set_source_files_properties(
    src/cap32/z80.cpp
    src/cap32/z80_cpc.cpp
    src/cap32/crtc.cpp
    src/cap32/psg.cpp
    src/cap32/cap32.cpp
    src/cap32/asic.cpp
    src/cap32/tape_fastload.cpp
    src/cpc_adapter.cpp
    PROPERTIES COMPILE_OPTIONS "-O3"
)
# code core 1 runs from SRAM must not become calls to memcpy in flash
set_source_files_properties(src/frank/cpc_video.c
    PROPERTIES COMPILE_OPTIONS "-fno-tree-loop-distribute-patterns")

# capsimg: legacy code's warnings
if(CPC_IPF)
set_source_files_properties(${CAPSIMG_SOURCES} PROPERTIES COMPILE_OPTIONS
    "-Wno-old-style-cast;-Wno-zero-as-null-pointer-constant;-Wno-parentheses;-Wno-reorder;-Wno-class-memaccess;-Wno-narrowing;-Wno-missing-field-initializers;-Wno-delete-non-virtual-dtor")
endif()

target_link_libraries(frank-cpc
    pico_stdlib pico_multicore hardware_dma hardware_pio hardware_clocks hardware_sync
    frank_video frank_audio frank_storage frank_input
)

# frank-sdk: the platform, the console, the image
frank_firmware(frank-cpc NAME ${CPC_IMAGE})
# SRAM: the Z80 (25 KB; Caprice32's own 98 KB), the two frames (150 KB), the RAM
# shadow and the ROMs take most of it; the main stack needs far less than 32 KB
frank_linker_script(frank-cpc STACK_KB 16)
# the Z80's code and the big arrays, lent to the menus' screen (src/frank/cpc_mem.c)
frank_linker_fragments(frank-cpc ${CMAKE_CURRENT_LIST_DIR}/ld)
