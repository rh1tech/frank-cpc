<a href="https://frank2350.com/"><img src="https://raw.githubusercontent.com/rh1tech/frank/master/.github/frank-banner.svg" alt="FRANK: small boards that run old computers and consoles. frank2350.com, rh1.tech, by Mikhail Matveev" width="100%"></a>

<p align="center"><a href="https://frank2350.com/"><b>frank2350.com</b></a> · <a href="https://frank2350.com/firmware">All firmware</a> · <a href="https://rh1.tech/">rh1.tech</a></p>

# FRANK CPC

Amstrad CPC 464 / 664 / 6128 emulator for the FRANK RP2350 boards, built on
[frank-sdk](https://github.com/rh1tech/frank-sdk). HDMI (with sound), VGA or composite
video; sound over HDMI, an I2S DAC or PWM; PS/2 and USB keyboards, NES/SNES and USB
gamepads; discs (`.DSK`), tapes (`.CDT`), cartridges (`.CPR`, Dandanator `.DAN`)
and snapshots (`.SNA`) from the SD card.

Based on [Caprice32](https://github.com/ColinPitrat/caprice32) by Ulrich Doewich, with the
[cpc4x](http://www.amstrad-cpc.de) adapter layer by Ulrich Cordes.

> **Code heritage:** Caprice32 provides the emulation core (CRTC, Gate Array, PPI 8255,
> FDC 765, AY-3-8912, the CPC Plus ASIC); the Z80 is [z80-core](https://github.com/rh1tech/z80-core), in
> assembly (`-DCPC_Z80=CAP32`: Caprice32's own). The board code (clocks, PSRAM, console, recovery,
> video, sound, SD card, USB, PS/2, NES pads) is frank-sdk's.

## Screenshots

| | |
|---|---|
| ![Welcome screen](screenshots/welcome.png) | ![File browser (F11)](screenshots/files.png) |
| ![The menu (F12)](screenshots/menu.png) | ![Settings](screenshots/settings.png) |
| ![BASIC boot screen](screenshots/screenshot1.jpg) | ![Prince of Persia](screenshots/screenshot3.jpg) |

The firmware's own screens are 640x480 in 256 colours and look like the CPC: MODE 1's
blue paper and bright yellow pen, bright cyan, the CPC's own character set (from the ROM on
the card), the selection in inverse video as its cursor, the 464's red, green and blue keys
for a stripe. The welcome screen is a CPC 6128 and its CTM644 monitor turning in wireframe,
as the CPC's 3D demos drew them.

## Boards

Every frank-sdk target with a picture. The board code is frank-sdk's:
`frank-sdk/docs/boards/<board>.md` has each one's pins.

| Target | Board | Video | Sound | Input |
|---|---|---|---|---|
| `M2` | FRANK M2 / Murmulator 2.0 pinout (FRANK, PGA, MegaFRANK, miniFRANK) | HDMI, VGA, composite | I2S DAC, PWM, HDMI | USB, PS/2, NES |
| `M1` | Murmulator 1.x + Pico 2 | HDMI (PIO), VGA | I2S DAC, PWM, HDMI | USB, PS/2, NES |
| `NA`, `NB` | FRANK Next rev A, rev B | HDMI | TLV320 (I2S), HDMI | USB |
| `FZ` | FRANK Z0 | HDMI | TLV320, PCM5122 HAT, HDMI | PIO-USB |
| `FN` | FRANK Nano | HDMI | HDMI | PIO-USB |
| `Z0` | Waveshare RP2350-PiZero | HDMI (PIO) | PCM5122 HAT, I2S, PWM, HDMI | USB / PIO-USB, PS/2, NES |
| `PB` | FRANK PGA rev B (M2 pinout, one-pin composite) | HDMI, VGA, composite (one pin, 501 MHz) | I2S DAC, PWM, HDMI | USB, PS/2, NES |
| `OP` | Olimex PICO-PC + Pico 2 (`PC` before frank-sdk renamed it) | HDMI, VGA | PWM, HDMI | USB, PS/2, NES |
| `OL` | Olimex RP2350pc | HDMI | ES8311, HDMI | USB |
| `AF` | Adafruit Fruit Jam | HDMI | TLV320, HDMI | PIO-USB |

`TW` (UKTailwind Pico Computer 3) builds from source with `-DFRANK_ALLOW_UNSTABLE=ON` but is
not released: frank-sdk marks it unstable, and it does not reach 504 MHz.

**PSRAM is required** (8 MB): the CPC's RAM, the disc tracks, tapes and cartridges live there.
A board without it shows a notice instead of starting.

## Performance

The emulator is paced by the sound output at 50 frames a second, like a PAL CPC. At 504 MHz
on an M2, one frame of emulation takes about 8.5 ms of the 20 ms a frame has (Prehistorik 2,
BASIC drawing lines). The release images all run at 504 MHz; 378 MHz is a setting.
`~C stat~` on the console shows the frame rate and the emulation time per frame.

The picture is 320×240: MODE 1 at its own size, MODE 0 doubled, MODE 2 at half its width
(80-column text is hard to read), and 240 of the CPC's ~270 lines.

## Usage

### SD card

1. Format an SD card as FAT32.
2. Extract [`sdcard/cpc.zip`](sdcard/cpc.zip) to the card's root: it creates `cpc/` with the
   ROMs (`cpc/rom/`: `cpc464.rom`, `cpc664.rom`, `cpc6128.rom`, `amsdos.rom`),
   `cpc/disk/` and `cpc/screenshot/`.
3. Copy your software into `cpc/disk/` (subdirectories are fine).
4. The Multiface II needs its own ROM, `cpc/rom/mf2.rom` (8 KB); it is not included.

Without the card (or without the ROMs) the board shows what is missing instead of starting.

### Keys

| Key | Action |
|---|---|
| F11 | File browser |
| F12 | The menu (the settings are in it) |
| F1 – F9, F10 | CPC f1 – f9, f0 (the keypad's digits too) |
| Alt, Insert | COPY |
| Delete | CLR |
| Backspace | DEL |
| Pause, Scroll Lock | Multiface II STOP |
| Ctrl+Alt+Del | Reset of the CPC |
| Print Screen | Screenshot to `/cpc/screenshot/CPC_NNNN.BMP` |
| Select + Start or Home (gamepad) | The menu |

The welcome screen stays about seven seconds; any button starts the CPC at once (and keeps
what would start at power-on from starting).

### File browser (F11)

The folder's discs, tapes, snapshots and cartridges on the left; on the right the chosen one
as the CPC would show it on a MODE 1 screen of its own: a disc's `CAT` (read from the image),
a tape's `RUN"` and its messages, a snapshot's machine, and what starts it. **Enter** (a
pad's A) on a disc puts it into drive A and starts it: the CPC is reset and `RUN"name` is
typed, the name read from the disc's catalogue (`DISC` or `DISK` first, then the BASIC
program, then a binary; `|CPM` for a CP/M disc). **Enter** on a tape resets the CPC and
types `RUN"` (`|TAPE` first on a 664/6128); a cartridge or a snapshot starts at once.
**Insert** (X) puts a disc into drive B, or a tape into the deck, without starting it.
**Esc** (B) goes up a folder, and from the card's root back to the CPC; **F11** (Start)
goes back from anywhere, **F12** to the menu; typing a name's first letters jumps to it.
The folder and the media are kept in `/cpc/cpc.ini`: they are back in at power-on.

**Discs are saved.** What the CPC writes to a `.DSK` (a game's saved position, your BASIC
program) goes back to the file on the card when the disc leaves the drive, when F11 or F12
opens, and before a restart. **Settings → Media → New blank disc** makes a formatted data
disc (`blank01.dsk`, ...) in drive B to save to.

### The menu and the settings (F12)

The menu over the paused CPC: resume, the file browser, run the disc in drive A or the tape,
save and load `/cpc/snapshot.sna`, Multiface STOP (with its ROM), reset, Settings. In the
settings the categories are on the left and their items on the right, each changed with
Left/Right and put to work when the menu closes; saved to `/cpc/cpc.ini` then.

| Category | Settings |
|---|---|
| Machine | model (464, 664, 6128) and memory (64K, 128K, 576K): the board restarts on leaving; CRTC type 0–4 and the manufacturer's name: from the next reset |
| Media | what is in each drive, the deck and the slot; eject, save discs, new blank disc; rewind, eject the tape; fast tape; remove the cartridge; autostart (drive A at power-on, off by default) |
| Picture | monitor (colour, green GT65, grey); the CRT look (scanlines or an aperture grille, HSTX HDMI) and how dark its lines |
| Sound | output (Board, the default; HDMI; I2S DAC; PWM; and the codec/HAT outputs where the board has them: the picture is plain DVI, which every monitor shows, until the output is HDMI, and Del held at power-on brings DVI back), volume, sound on/off, mono or stereo |
| Controls | gamepad (CPC joystick, cursor keys, off), keyboard layout (English, French, Spanish, German) |
| System | speed (50–400%), pace (real or unlimited), CPU clock (next start: the board restarts on leaving), the welcome screen, the clocks running, the version |

The menus' 640x480 screen takes 300 KB of SRAM, more than is free while the CPC runs: its
rows are the emulator's own SRAM (the two frames, the RAM's shadow, the ROMs and the Z80's
code, `ld/`), put aside in PSRAM (the code loaded again from flash) while the menus are
shown, as frank-build and frank-c64 do (`src/frank/cpc_mem.c`). On an output without
640x480 (composite, VGA through DispHSTX) the menus are halved onto its 320x240.
`tools/host_render.sh` renders them on the desktop (`SD=` a copy of the card).

`cpc.ini` also takes `autorun=` (typed at power-on; `\r` is RETURN, `\n` a ten-second pause).
The earlier firmware's keys are read as before.

### Gamepad

| Button | Joystick preset | Cursor keys preset |
|---|---|---|
| D-pad | joystick directions | cursor keys |
| South / West (A, X on Xbox) | FIRE 1 | COPY |
| East / North (B, Y on Xbox) | FIRE 2 | SPACE |
| Start | SPACE | RETURN |

## Building

Prerequisites: the [Pico SDK](https://github.com/raspberrypi/pico-sdk) 2.2 (`PICO_SDK_PATH`,
or `~/pico/pico-sdk`), the ARM GCC toolchain, CMake and Ninja.

```bash
git clone --recurse-submodules https://github.com/rh1tech/frank-cpc.git
cd frank-cpc
./build.sh M2                              # bench build: USB CDC console, PS/2 + NES input
./build.sh M2 hid                          # release build: USB is the keyboard/gamepad host
./build.sh M2 hid -DFRANK_VIDEO_OUT=vga    # VGA (M1, M2, PB, OP)
./build.sh PB hid -DFRANK_VIDEO_OUT=cvbs   # the one-pin composite (PB, 501 MHz)
./build.sh M2 hid -DFRANK_VIDEO_OUT=composite   # composite PAL (M2)
./build.sh Z0 hid                          # another board
```

Output: `build/<board>[-hid][-options]/<board>_frank-cpc_<output>_<MHz>.uf2`.

### Release

```bash
./release.sh 2.01
```

Builds every board × output into `release/` as `<board>_frank-cpc_<output>_504_<A_BB>.uf2`.

### Flashing

```bash
./flash.sh PGA                     # a board named in ~/.config/frank/bench.yaml
picotool load -v -x build/m2/m2_frank-cpc_hdmi_504.uf2   # a board in BOOTSEL
```

`flash.sh` uses frank-sdk's bench tool (`frank-sdk/mcp`, see `frank-sdk/docs/bench.md`):
`~BOOT~` on the board's USB console, then `picotool load`. The bench build's console also
takes commands: `~C help~` lists them (`load`, `mount`, `eject`, `run`, `newdisc`, `save`,
`rm`, `reset`, `stat`, `files`, `shot`, `speed`, `regs`, `peek`, `key`, `type`).

## License

Copyright © 2026 Mikhail Matveev &lt;xtreme@rh1.tech&gt;

The frank-cpc port and platform layer are licensed under the
[GNU General Public License v3.0](LICENSE).

| Component | Author | License | Where |
|---|---|---|---|
| Caprice32 (CPC emulation engine) | Ulrich Doewich | GPL-2.0-or-later | `src/cap32/` |
| [z80-core](https://github.com/rh1tech/z80-core) (the Z80) | Mikhail Matveev | GPL-3.0-or-later | `src/z80_core/` |
| cpc4x (CPC adapter layer) | Ulrich Cordes | GPL-2.0-or-later | `src/cpc_adapter.cpp` |
| SPS Decoder Library (capsimg) | KryoFlux / SPS | MAME-style non-commercial | `src/capsimg/`, not in the released firmware |
| frank-sdk (board code and drivers; its third-party parts keep their licences) | Mikhail Matveev | MIT | `frank-sdk/` |

> **IPF discs and capsimg:** the SPS Decoder Library has a [non-commercial
> licence](src/capsimg/LICENCE.txt), which does not go with Caprice32's GPL. The released
> firmware does not contain it and does not open `.IPF`. For your own use, build with
> `-DCPC_IPF=ON`; do not give such a build to others.

> **ROMs:** the CPC ROM images in `sdcard/cpc.zip` are copyright Amstrad plc and Locomotive
> Software. Amstrad has kindly given its permission for their distribution with emulators, and
> keeps the copyright. They are not under the GPL.

## Acknowledgments

- **Ulrich Doewich** for [Caprice32](https://github.com/ColinPitrat/caprice32), and
  **Colin Pitrat** for maintaining it.
- **Ulrich Cordes** for [cpc4x](http://www.amstrad-cpc.de).
- **KryoFlux / The Software Preservation Society** for the SPS Decoder Library.
- The **Murmulator** community for hardware designs and testing.
- The **Raspberry Pi Foundation** for the RP2350 and the Pico SDK.

## Author

Mikhail Matveev &lt;xtreme@rh1.tech&gt;

[https://rh1.tech](https://rh1.tech) · [GitHub](https://github.com/rh1tech/frank-cpc)
