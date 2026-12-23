/*
 * frank-cpc: z80-core (../z80_core) as Caprice32's Z80, in place of z80.cpp
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * https://github.com/rh1tech/frank-cpc
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * z80.cpp runs an instruction and then the CRTC, the sound, the FDC and the
 * tape for as long as it took. This does the same to the outside, but the
 * Z80 runs ahead, up to where the CRTC could next interrupt it or end the
 * frame, and the others follow when it touches them: at a port, or when it
 * writes to RAM that is being shown. While the FDC transfers or the tape
 * runs, it is an instruction at a time here too.
 *
 * The base 64 KB are in ram_shadow only (z80_sync_ram_back() before the
 * copy in PSRAM is used).
 */
#include "z80.h"
#include "cap32.h"
#include "crtc.h"
#include "asic.h"
#include "cpc_dandanator.h"
#include "tape_fastload.h"
#include "z80_core.h"
#include <climits>
#include <cstring>

/* .emu_text is lent to the menus, also while the engine is set up: only what
 * runs inside z80_execute() may be there (src/frank/cpc_mem.c) */
#define HOT __attribute__((section(".emu_text.z80")))
#define RAM_CODE __attribute__((section(".time_critical.z80_cpc")))

extern t_CPC CPC;
extern t_FDC FDC;
extern t_GateArray GateArray;
extern t_PSG PSG;
extern t_VDU VDU;
extern asic_t asic;
extern byte *membank_read[4], *membank_write[4];
extern byte *pbRAM;
extern int iTapeCycleCount;
extern void Tape_UpdateLevel();
extern byte fdc_read_data();
extern void fdc_write_data(byte val);
extern void Synthesizer_Stereo16();
extern "C" int cpc_mf2_read(word addr, byte *val);
extern "C" int cpc_mf2_write(word addr, byte val);

enum { FDC_TO_CPU = 0, EXEC_PHASE = 1, OVERRUN_flag = 16 };

t_z80regs z80;              /* int_pending is live, the registers between z80_regs_store and _load */
byte *membank_read_fast[4]; /* SRAM: the shadow of the lower 64 KB, or a ROM */
byte ram_shadow[65536] __attribute__((aligned(4), section(".emu_bss.ram_shadow")));

extern "C" {
z80_t cpc_z80;
byte *cpc_z80_rpage[4], *cpc_z80_wpage[4];
}
static byte *write_page[4];     /* cpc_z80_wpage without what is being shown */
static byte base_page[4];       /* the 16 KB of the base RAM there; 31: none */
static int hidden;              /* pages taken out of cpc_z80_wpage */
static unsigned map_key;        /* what map_pages() has looked at besides the banks */
static int budget, seen;        /* the run's T-states; those the others have had */
static bool running, tail;

/* ---- Memory --------------------------------------------------------------------- */

static inline unsigned key() {
   return (CPC.mf2 & MF2_RUNNING) | (CPC.model > 2 && GateArray.registerPageOn ? 1 : 0);
}

static void RAM_CODE map_pages() {
   map_key = key();
   for (int n = 0; n < 4; ++n) {
      byte *w = membank_write[n];
      base_page[n] = 31;
      if (pbRAM && w >= pbRAM && w < pbRAM + 65536) {
         base_page[n] = (w - pbRAM) >> 14;
         w = ram_shadow + (w - pbRAM);
      }
      cpc_z80_rpage[n] = membank_read_fast[n];
      write_page[n] = w;
   }
   if (map_key & MF2_RUNNING) cpc_z80_rpage[0] = write_page[0] = nullptr;
   if (map_key & 1) write_page[1] = nullptr;   /* the ASIC's registers */
   std::memcpy(cpc_z80_wpage, write_page, sizeof write_page);
   hidden = 0;
}

void z80_invalidate_read_cache() {
   for (int n = 0; n < 4; ++n) {
      byte *bank = membank_read[n];
      membank_read_fast[n] = pbRAM && bank >= pbRAM && bank < pbRAM + 65536 ? ram_shadow + (bank - pbRAM) : bank;
   }
   map_pages();
}

void z80_sync_ram_shadow() {
   if (pbRAM) std::memcpy(ram_shadow, pbRAM, 65536);
}

void z80_sync_ram_back() {
   if (pbRAM) std::memcpy(pbRAM, ram_shadow, 65536);
}

byte z80_read_mem(word addr) {
   byte val;
   if (addr < 0x4000 && (CPC.mf2 & MF2_RUNNING) && cpc_mf2_read(addr, &val)) return val;
   return membank_read_fast[addr >> 14][addr & 0x3fff];
}

void z80_write_mem(word addr, byte val) {
   if (addr < 0x4000 && (CPC.mf2 & MF2_RUNNING) && cpc_mf2_write(addr, val)) return;
   byte *p = membank_write[addr >> 14] + (addr & 0x3fff);
   if (p >= pbRAM && p < pbRAM + 65536) p = ram_shadow + (p - pbRAM);
   *p = val;
}

/* ---- The others follow ------------------------------------------------------------ */

static void HOT advance(int cycles) {
   if (cycles <= 0) return;
   crtc_cycle(cycles >> 2);
   if (CPC.snd_enabled) {
      PSG.cycle_count.high += cycles;
      /* signed: it may be -1 after a sample */
      while (static_cast<int>(PSG.cycle_count.high) >= static_cast<int>(CPC.snd_cycle_count_init.high) &&
             !PSG.buffer_full) {
         PSG.cycle_count.both -= CPC.snd_cycle_count_init.both;
         Synthesizer_Stereo16();
      }
   }
   if (__builtin_expect(FDC.phase == EXEC_PHASE, 0)) {
      FDC.timeout -= cycles;
      if (FDC.timeout <= 0) {
         FDC.flags |= OVERRUN_flag;
         if (FDC.cmd_direction == FDC_TO_CPU) fdc_read_data();
         else fdc_write_data(0xff);
      }
   }
   if (__builtin_expect(CPC.tape_motor && CPC.tape_play_button, 0)) {
      iTapeCycleCount -= cycles;
      if (iTapeCycleCount <= 0) Tape_UpdateLevel();
   }
   CPC.cycle_count -= cycles;
}

/* to `at` T-states into the instruction that runs */
static inline void follow(int at) {
   if (!running) return;
   const int now = budget - (cpc_z80.left + cpc_z80.hold) + at;
   const int d = now - seen;
   seen = now;
   advance(d);
}

/* the run ends after this instruction */
static inline void stop() {
   budget -= cpc_z80.left + cpc_z80.hold;
   cpc_z80.left = cpc_z80.hold = 0;
}

extern "C" {

HOT uint8_t cpc_z80_read(uint16_t addr) { return z80_read_mem(addr); }

HOT void cpc_z80_write(uint16_t addr, uint8_t val) {
   follow(0);
   if (GateArray.registerPageOn && (addr & 0xC000) == 0x4000 && CPC.model > 2) {
      const bool mem = asic_register_page_write(addr, val);
      stop();
      if (!mem) return;
   }
   z80_write_mem(addr, val);
}

HOT uint8_t cpc_z80_in(uint16_t port, int at) {
   reg_pair p;
   p.d = port;
   follow(at);
   return z80_IN_handler(p);
}

HOT void cpc_z80_out(uint16_t port, uint8_t val, int at) {
   reg_pair p;
   p.d = port;
   follow(at);
   z80_OUT_handler(p, val);
   stop();
}

HOT void cpc_z80_iff(z80_t *) {}

HOT int cpc_z80_accept(z80_t *z, uint16_t) {
   if (!(z->state & Z80_IFF1)) return 0;
   byte bus = 0xff; /* standard CPC: Gate Array puts 0xFF on bus */
   if (z->im == 2 && CPC.model > 2 && asic.irq_cause > 0) {
      static const byte offset[5] = {0, 6, 4, 2, 0}; /* raster (PRI), DMA ch2, ch1, ch0 */
      bus = (asic.interrupt_vector & 0xF8) | (asic.irq_cause < 5 ? offset[asic.irq_cause] : 0);
   }
   z80.int_pending = 0;
   GateArray.sl_count &= 0x1f; /* clear bit 5 of GA scanline counter */
   const int cycles = (z->im == 2 ? 28 : 20) - (z->tail == z->left ? 4 : 0);
   z80_core_accept(z, Z80_IRQ(bus));
   z->irq = Z80_IRQ_NONE;
   if (CPC.model > 2) asic.irq_cause = 0;
   return cycles;
}

} // extern "C"

/* ---- Registers ------------------------------------------------------------------------ */

void z80_regs_store() {
   const z80_t *c = &cpc_z80;
   z80.AF.d = c->af.w;      z80.BC.d = c->bc.w;      z80.DE.d = c->de.w;      z80.HL.d = c->hl.w;
   z80.AFx.d = c->af_alt.w; z80.BCx.d = c->bc_alt.w; z80.DEx.d = c->de_alt.w; z80.HLx.d = c->hl_alt.w;
   z80.IX.d = c->ix.w;      z80.IY.d = c->iy.w;      z80.SP.d = c->sp.w;
   z80.HALT = c->state & Z80_HALTED ? 1 : 0;
   z80.PC.d = static_cast<word>(c->pc.w - z80.HALT); /* Caprice32's stays at the HALT */
   z80.I = c->i;
   z80.R = c->r;
   z80.Rb7 = c->r & 0x80;
   z80.IFF1 = c->state & Z80_IFF1 ? Pflag : 0;
   z80.IFF2 = c->state & Z80_IFF2 ? Pflag : 0;
   z80.IM = c->im;
   z80.EI_issued = c->state & Z80_SHIELD ? 1 : 0;
}

void z80_regs_load() {
   z80_t *c = &cpc_z80;
   c->af.w = z80.AF.w.l;      c->bc.w = z80.BC.w.l;      c->de.w = z80.DE.w.l;      c->hl.w = z80.HL.w.l;
   c->af_alt.w = z80.AFx.w.l; c->bc_alt.w = z80.BCx.w.l; c->de_alt.w = z80.DEx.w.l; c->hl_alt.w = z80.HLx.w.l;
   c->ix.w = z80.IX.w.l;      c->iy.w = z80.IY.w.l;      c->sp.w = z80.SP.w.l;
   c->pc.w = static_cast<word>(z80.PC.w.l + (z80.HALT ? 1 : 0));
   c->i = z80.I;
   c->r = z80.R;
   c->im = z80.IM;
   c->state = (z80.IFF1 ? Z80_IFF1 : 0) | (z80.IFF2 ? Z80_IFF2 : 0) | (z80.HALT ? Z80_HALTED : 0);
   c->q = 0;
   tail = false;
}

void z80_reset() {
   z80 = t_z80regs();
   z80.IX.w.l = z80.IY.w.l = 0xffff; // IX and IY are FFFF after a reset!
   z80.AF.b.l = Zflag;
   z80_core_reset(&cpc_z80);
   z80_regs_load();
}

void z80_init_tables() {}

/* ---- The loop -------------------------------------------------------------------------- */

/* the Dandanator watches for LD (IX/IY+d),A and RET */
static void dandanator_step(word pc, word sp) {
   const byte op = z80_read_mem(pc), next = z80_read_mem(pc + 1);
   if ((op == 0xdd || op == 0xfd) && next == 0x77) {
      dandanator_trap_write(pc, z80_read_mem(pc + 2), cpc_z80.af.hi);
   } else if (cpc_z80.sp.w == static_cast<word>(sp + 2) &&
              (op == 0xc9 || (op & 0xc7) == 0xc0 || (op == 0xed && (next & 0xc7) == 0x45))) {
      dandanator_trap_ret();
   }
}

HOT int z80_execute() {
   while (true) {
      const bool taping = CPC.tape_motor && CPC.tape_play_button;
      if (__builtin_expect(taping, 0)) {
         z80.PC.d = cpc_z80.pc.w;
         if (tape_try_fastload()) continue;
      }
      const bool dan = dandanator_is_inserted();

      if (__builtin_expect(key() != map_key, 0)) map_pages();
      unsigned shown;
      budget = crtc_quiet(&shown) * 4;
      if (__builtin_expect(taping || dan || FDC.phase == EXEC_PHASE, 0)) budget = 1;
      if (shown | hidden) {
         hidden = 0;
         for (int n = 0; n < 4; ++n) {
            const bool hide = (shown >> base_page[n]) & 1;
            cpc_z80_wpage[n] = hide ? nullptr : write_page[n];
            hidden |= hide;
         }
      }

      cpc_z80.irq = z80.int_pending ? Z80_IRQ(0xff) : Z80_IRQ_NONE;
      cpc_z80.tail = tail ? budget : INT_MIN;
      seen = 0;
      running = true;
      const word pc = cpc_z80.pc.w, sp = cpc_z80.sp.w;
      const int left = z80_core_run(&cpc_z80, budget);
      running = false;
      tail = cpc_z80.tail == left;
      if (__builtin_expect(dan, 0)) dandanator_step(pc, sp);
      advance(budget - left - seen);

      if (VDU.frame_completed) {
         VDU.frame_completed = 0;
         return EC_FRAME_COMPLETE;
      }
      if (PSG.buffer_full) {
         PSG.buffer_full = 0;
         return EC_SOUND_BUFFER;
      }
      if (CPC.cycle_count <= 0) {
         CPC.cycle_count += CYCLE_COUNT_INIT;
         return EC_CYCLE_COUNT;
      }
   }
}
