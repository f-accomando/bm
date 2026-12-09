/*
 * snes_bus.c: the memory map (LoROM, HiROM, WRAM, battery RAM), the registers of the PPU and the CPU, the
 * joypads, DMA and HDMA, the clock of the frame, and the ROM loader. The time is in master clocks (21.477 MHz):
 * a line is 1364 of them, a frame 262 lines. Original code.
 */
#include "snes_int.h"
#include "snes_sa1.h"

#include <stdlib.h>
#include <string.h>

int snes_clk;

#define LINE_CLK 1364

/* ------------------------------------------------------------------ the memory map */
static uint8_t cpu_reg_read(uint16_t o);
static void cpu_reg_write(uint16_t o, uint8_t v);
/* The sound CPU runs lazily: it is brought up to the main CPU's time (65 sound cycles to a line of LINE_CLK) when the main CPU reads or writes one of
 * its four ports, and at the end of every 16th line. It makes the same answers as running it in quarters of a line (the CPU sees a port as the sound
 * CPU has it at that time), and the CPU's and the sound CPU's code stop pushing each other out of the instruction cache 262 times a frame. */
#define SPC_LAG_LINES 16
#define PORT_BUSY 64                            /* port accesses in a frame above which the sound runs with no lead (see snes_frame_break) */
static int32_t spc_done;                        /* sound cycles run in this frame (the last instruction may go a little over the target) */
static int32_t spc_lead;                        /* sound cycles run ahead of the CPU clock (see snes_frame_break) */
static uint32_t acc_spc, acc_spc_m[3], n_spc_sync;       /* the time and the cache misses of the sound CPU in this frame, timed frames only (see snes_frame) */
static void (*meter_fn)(uint32_t *);
static void (*meter_ev_fn)(int);
static void spc_sync_pos(uint32_t pos)
{
    const int32_t target = (int32_t)((pos * 65u) / LINE_CLK);
    if (target - spc_done < 3) return;
    if (snes_now_us && meter_fn) {
        uint32_t m0[3], m1[3];
        const uint32_t a = snes_now_us();
        meter_fn(m0);
        spc_done += spc_run(target - spc_done);
        acc_spc += snes_now_us() - a; n_spc_sync++;
        meter_fn(m1);
        for (int i = 0; i < 3; i++) acc_spc_m[i] += m1[i] - m0[i];
    } else if (snes_now_us) {
        const uint32_t a = snes_now_us();
        spc_done += spc_run(target - spc_done);
        acc_spc += snes_now_us() - a; n_spc_sync++;
    } else {
        spc_done += spc_run(target - spc_done);
    }
    spc_lead = 0;
}
static uint32_t n_port, n_port_prev;          /* the CPU's accesses to the sound ports in this frame and in the last one */
static void spc_sync(void)
{
    n_port++;
    const uint32_t pos = (uint32_t)S.line * LINE_CLK + (uint32_t)(snes_clk > 0 ? snes_clk : 0);
    const int32_t target = (int32_t)((pos * 65u) / LINE_CLK);
    if (spc_lead > 0 && spc_done > target) {
        int32_t drop = spc_done - target;
        if (drop > spc_lead) drop = spc_lead;
        spc_done -= drop;
        spc_lead -= drop;
    }
    spc_sync_pos(pos);
}

/* The Super FX runs lazily like the sound CPU: while it runs, the CPU is not stopped every quarter of a line to let it catch up (each switch pushes the
 * code of the one out of the instruction cache of the other). It is brought up to the CPU's time when the CPU touches it: a register of the Super FX
 * ($3000-$34FF), the cart RAM (the page tables of the RAM are off while it runs, so the CPU's reads and writes come here) and the vectors; and at
 * the end of a line when the CPU waits for an interrupt, else every GSU_LAG_LINES lines. A touch that finds it less than GSU_QUANT clocks behind does
 * nothing, unless it is a write to a register: a poll loop on the status register would run it in tiny pieces (the CPU sees the status of the last
 * piece, at most GSU_QUANT clocks old: the CPU spins for up to a line and the job ends that much later in its time, which a game does not notice). */
#ifndef GSU_QUANT
#define GSU_QUANT 1364
#endif
#ifndef GSU_LAG_LINES
#define GSU_LAG_LINES 4
#endif
static int32_t gsu_done;                        /* master clocks of this frame the Super FX has been run to */
static uint32_t acc_gsu, n_gsu_sync;            /* the time of the Super FX in this frame, timed frames only */
static int gsu_tab_off;                         /* 1: the page table of the cart RAM is off */
static uint16_t gsu_ram_pg[1024]; static const uint8_t *gsu_ram_ptr[1024]; static int gsu_ram_n;
static void gsu_tab_update(void)
{
    const int off = gsu_go();
    if (off == gsu_tab_off) return;
    gsu_tab_off = off;
    for (int i = 0; i < gsu_ram_n; i++) snes_rtab[gsu_ram_pg[i]] = off ? NULL : gsu_ram_ptr[i];
}
static void gsu_sync_pos(uint32_t pos, int force)
{
    if (!gsu_go()) { gsu_done = (int32_t)pos; gsu_tab_update(); return; }
    const int32_t d = (int32_t)pos - gsu_done;
    if (d < (force ? 1 : GSU_QUANT)) return;
    if (snes_now_us) {
        const uint32_t a = snes_now_us();
        gsu_run(d);
        acc_gsu += snes_now_us() - a; n_gsu_sync++;
    } else gsu_run(d);
    gsu_done = (int32_t)pos;
    gsu_tab_update();
}
static void gsu_sync(int force) { gsu_sync_pos((uint32_t)S.line * LINE_CLK + (uint32_t)(snes_clk > 0 ? snes_clk : 0), force); }
static uint32_t acc_dma;             /* microseconds of the general DMA in this frame (timed at the write to $420B) */

static inline uint8_t rom_byte(uint32_t o)
{
    if (o >= S.rom_size) o %= S.rom_size;
    return S.rom[o];
}

static const uint8_t *gsu_map_ptr(uint32_t a, int page);

/* The DSP-1/2/3/4 cartridge (docs/progress/snes-dsp.md): the chip runs lazily, like the Super FX. The ports are in the map of the cartridge. */
static int32_t dsp_done;                        /* master clocks of this frame the chip has been run to */
static inline int dsp_port(uint32_t a)          /* 0: not a port, 1: DR, 2: SR */
{
    const unsigned b7 = (a >> 16) & 0x7F, off = a & 0xFFFF;
    switch (S.dsp_map) {
    case 0: return (b7 >= 0x20 && b7 < 0x40 && off >= 0x8000) ? (off < 0xC000 ? 1 : 2) : 0;
    case 1: return (b7 >= 0x60 && b7 < 0x70 && off < 0x8000) ? (off < 0x4000 ? 1 : 2) : 0;
    default: return (b7 < 0x20 && off >= 0x6000 && off < 0x8000) ? (off < 0x7000 ? 1 : 2) : 0;
    }
}
static void dsp_sync_pos(uint32_t pos)
{
    int32_t d = (int32_t)pos - dsp_done;
    dsp_done = (int32_t)pos;
    if (d > 262 * LINE_CLK) d = 262 * LINE_CLK;
    if (d > 0) dsp77_run(d);
}
static void dsp_sync(void) { dsp_sync_pos((uint32_t)S.line * LINE_CLK + (uint32_t)(snes_clk > 0 ? snes_clk : 0)); }

static uint8_t raw_read(uint32_t a)
{
    const unsigned bank = a >> 16, off = a & 0xFFFF;
    if (S.sa1) { uint8_t sv; if (sa1_cpu_read(a, &sv)) return sv; }
    if (S.dsp) {
        const int pt = dsp_port(a);
        if (pt) {
            if (!dsp77_ready()) return pt == 2 ? 0x80 : 0;                  /* no firmware: RQM stays set, so a game does not wait for ever */
            dsp_sync();
#ifdef SNES_TRACE
            { const uint8_t r = pt == 1 ? dsp77_read_dr() : dsp77_read_sr(); if (snes_trace.dsp) snes_trace.dsp(pt == 1 ? 0 : 2, a, r); return r; }
#endif
            return pt == 1 ? dsp77_read_dr() : dsp77_read_sr();
        }
    }
    if (S.gsu && bank != 0x7E && bank != 0x7F) {
        const unsigned b7 = bank & 0x7F;
        if (b7 < 0x40) {
            if (off >= 0x3000 && off < 0x3500) { gsu_sync(0); return gsu_read((uint16_t)off); }
            if (off >= 0xFFE0) { gsu_sync(1); if (gsu_owns_rom()) return gsu_vector_byte((uint16_t)off); }
        }
        if (b7 >= 0x40 || off >= 0x6000) {
            const uint8_t *p = gsu_map_ptr(a, 0);
            if (gsu_tab_off && p >= S.sram && p < S.sram + sizeof S.sram) gsu_sync(0);
            return p ? *p : 0;
        }
    }
    if (bank == 0x7E) return S.wram[off];
    if (bank == 0x7F) return S.wram[0x10000 + off];
    if ((bank & 0x7F) < 0x40) {
        if (off < 0x2000) return S.wram[off];
        if (off < 0x2100) return 0;
        if (off < 0x2200) return snes_ppu_read((uint16_t)off);
        if (off < 0x4000) return 0;
        if (off == 0x4016) { if (S.joystrobe) return (uint8_t)(S.joy1 >> 15 & 1); uint8_t b = S.joyshift1 >> 15 & 1; S.joyshift1 = (uint16_t)((S.joyshift1 << 1) | 1); return b; }
        if (off == 0x4017) { if (S.joystrobe) return (uint8_t)((S.joy2 >> 15 & 1) | 0x1C); uint8_t b = S.joyshift2 >> 15 & 1; S.joyshift2 = (uint16_t)((S.joyshift2 << 1) | 1); return b | 0x1C; }
        if (off < 0x4200) return 0;
        if (off < 0x4380) return cpu_reg_read((uint16_t)off);
        if (off < 0x6000) return 0;
        if (off < 0x8000) {
            if (S.hirom && S.sram_size && (bank & 0x7F) >= 0x20)
                return S.sram[(((bank & 0x1F) * 0x2000) + (off - 0x6000)) & (S.sram_size - 1)];
            return 0;
        }
        if (S.hirom) return rom_byte(((bank & 0x3F) << 16) | off);
        return rom_byte(((bank & 0x7F) << 15) | (off & 0x7FFF));
    }
    if (S.hirom) return rom_byte(((bank & 0x3F) << 16) | off);
    if ((bank & 0x7F) >= 0x70 && off < 0x8000) {
        if (S.sram_size) return S.sram[off & (S.sram_size - 1)];
        return 0;
    }
    return rom_byte(((bank & 0x7F) << 15) | (off & 0x7FFF));
}

static void raw_write(uint32_t a, uint8_t v)
{
    const unsigned bank = a >> 16, off = a & 0xFFFF;
    if (S.sa1 && sa1_cpu_write(a, v)) return;
    if (S.dsp) {
        const int pt = dsp_port(a);
        if (pt) { if (pt == 1 && dsp77_ready()) {
#ifdef SNES_TRACE
                if (snes_trace.dsp) snes_trace.dsp(1, a, v);
#endif
                dsp_sync(); dsp77_write_dr(v); } return; }
    }
    if (S.gsu && bank != 0x7E && bank != 0x7F) {
        const unsigned b7 = bank & 0x7F;
        if (b7 < 0x40 && off >= 0x3000 && off < 0x3500) { gsu_sync(1); gsu_write((uint16_t)off, v); gsu_tab_update(); return; }
        if (b7 >= 0x40 || off >= 0x6000) {                      /* the cart RAM: the only writable memory of the cart */
            const uint8_t *p = (b7 < 0x40 || b7 == 0x70 || b7 == 0x71) ? gsu_map_ptr(a & ~0x800000u, 0) : NULL;
            if (p && p >= S.sram && p < S.sram + sizeof S.sram) { if (gsu_tab_off) gsu_sync(0); *(uint8_t *)p = v; S.sram_dirty = 1; }
            return;
        }
    }
    if (bank == 0x7E) { S.wram[off] = v; return; }
    if (bank == 0x7F) { S.wram[0x10000 + off] = v; return; }
    if ((bank & 0x7F) < 0x40) {
        if (off < 0x2000) { S.wram[off] = v; return; }
        if (off < 0x2200) { snes_ppu_write((uint16_t)off, v); return; }
        if (off < 0x4000) return;
        if (off == 0x4016) {
            if (S.joystrobe && !(v & 1)) { S.joyshift1 = S.joy1; S.joyshift2 = S.joy2; }
            S.joystrobe = v & 1;
            if (S.joystrobe) { S.joyshift1 = S.joy1; S.joyshift2 = S.joy2; }
            return;
        }
        if (off < 0x4200) return;
        if (off < 0x4380) { cpu_reg_write((uint16_t)off, v); return; }
        if (off >= 0x6000 && off < 0x8000 && S.hirom && S.sram_size && (bank & 0x7F) >= 0x20) {
            S.sram[(((bank & 0x1F) * 0x2000) + (off - 0x6000)) & (S.sram_size - 1)] = v;
            S.sram_dirty = 1;
        }
        return;
    }
    if (!S.hirom && (bank & 0x7F) >= 0x70 && off < 0x8000 && S.sram_size) {
        S.sram[off & (S.sram_size - 1)] = v;
        S.sram_dirty = 1;
    }
}

/* the time one access takes, in master clocks */
static inline int access_clk(uint32_t a)
{
    const unsigned bank = a >> 16, off = a & 0xFFFF;
    if (bank == 0x7E || bank == 0x7F) return 8;
    if ((bank & 0x7F) < 0x40) {
        if (off < 0x2000) return 8;
        if (off < 0x4000) return 6;
        if (off < 0x4200) return 12;
        if (off < 0x6000) return 6;
        if (off < 0x8000) return 8;
        return (bank & 0x80) && (S.memsel & 1) ? 6 : 8;
    }
    return (bank & 0x80) && (S.memsel & 1) ? 6 : 8;
}

/* ------------------------------------------------------------------ the memory map as pages */
/* the byte that raw_read returns for plain memory, as a pointer; NULL for the registers and for what reads as 0 (the same cases as raw_read) */
/* the Super FX cartridge: LoROM banks $00-$3F, 64 KB ROM banks $40-$5F, the cart RAM at $70-$71 and at $6000-$7FFF of the low banks */
static const uint8_t *gsu_map_ptr(uint32_t a, int page)   /* page 1: for the page tables (the vectors are slow) */
{
    const unsigned bank = a >> 16, off = a & 0xFFFF, b7 = bank & 0x7F;
    const uint32_t rm = gsu_ram_mask();
    uint32_t o;
    if (bank == 0x7E) return &S.wram[off];
    if (bank == 0x7F) return &S.wram[0x10000 + off];
    if (b7 < 0x40) {
        if (off < 0x2000) return &S.wram[off];
        if (off < 0x6000) return NULL;
        if (off < 0x8000) return &S.sram[(off - 0x6000) & rm];
        if (page && off >= 0xF000) return NULL;                         /* the vectors: the pattern while the GSU owns the ROM */
        o = ((uint32_t)b7 << 15) | (off & 0x7FFF);
    } else if (b7 < 0x60) {
        o = ((uint32_t)(b7 & 0x1F) << 16) | off;
    } else if (b7 == 0x70 || b7 == 0x71) {
        return &S.sram[(((uint32_t)(b7 & 1) << 16) | off) & rm];
    } else return NULL;
    if (o >= S.rom_size) o %= S.rom_size;
    return &S.rom[o];
}

static const uint8_t *map_ptr(uint32_t a)
{
    if (S.sa1) { const uint8_t *sp; if (sa1_cpu_map(a, &sp)) return sp; }
    if (S.gsu) return gsu_map_ptr(a, 1);
    if (S.dsp && dsp_port(a)) return NULL;                         /* the ports: the slow path */
    const unsigned bank = a >> 16, off = a & 0xFFFF;
    if (bank == 0x7E) return &S.wram[off];
    if (bank == 0x7F) return &S.wram[0x10000 + off];
    if ((bank & 0x7F) < 0x40) {
        if (off < 0x2000) return &S.wram[off];
        if (off < 0x6000) return NULL;
        if (off < 0x8000) {
            if (S.hirom && S.sram_size && (bank & 0x7F) >= 0x20)
                return &S.sram[(((bank & 0x1F) * 0x2000) + (off - 0x6000)) & (S.sram_size - 1)];
            return NULL;
        }
        if (S.hirom) { uint32_t o = ((bank & 0x3F) << 16) | off; if (o >= S.rom_size) o %= S.rom_size; return &S.rom[o]; }
        { uint32_t o = ((bank & 0x7F) << 15) | (off & 0x7FFF); if (o >= S.rom_size) o %= S.rom_size; return &S.rom[o]; }
    }
    if (S.hirom) { uint32_t o = ((bank & 0x3F) << 16) | off; if (o >= S.rom_size) o %= S.rom_size; return &S.rom[o]; }
    if ((bank & 0x7F) >= 0x70 && off < 0x8000) return S.sram_size ? &S.sram[off & (S.sram_size - 1)] : NULL;
    { uint32_t o = ((bank & 0x7F) << 15) | (off & 0x7FFF); if (o >= S.rom_size) o %= S.rom_size; return &S.rom[o]; }
}

const uint8_t *snes_rtab[4096];
uint8_t *snes_wtab[4096];
uint8_t snes_ctab[4096];

/* A page is fast when its first and last byte are plain memory at the same distance (no mirror wraps inside the page) and cost the same clocks. */
void snes_map_build(void)
{
    gsu_ram_n = 0;
    for (unsigned pg = 0; pg < 4096; pg++) {
        const uint32_t base = (uint32_t)pg << 12;
        snes_rtab[pg] = NULL; snes_wtab[pg] = NULL; snes_ctab[pg] = 0;
        if (!S.rom) continue;
        const uint8_t *p0 = map_ptr(base), *p1 = map_ptr(base + 0xFFF);
        const int c0 = access_clk(base), c1 = access_clk(base + 0xFFF);
        if (!p0 || !p1 || p1 != p0 + 0xFFF || c0 != c1) continue;
        snes_rtab[pg] = p0;
        snes_ctab[pg] = (uint8_t)c0;
        if (p0 >= S.wram && p0 < S.wram + sizeof S.wram) snes_wtab[pg] = (uint8_t *)p0;
        else if (S.gsu && p0 >= S.sram && p0 < S.sram + sizeof S.sram && gsu_ram_n < 1024) { gsu_ram_pg[gsu_ram_n] = (uint16_t)pg; gsu_ram_ptr[gsu_ram_n++] = p0; }
    }
    gsu_tab_off = 0;
    if (S.gsu) gsu_tab_update();               /* a Super FX that is running keeps the RAM pages off */
}

/* The slow bus path counted in the timed frames (snes_now_us is set): what the CPU reaches through snes_read and snes_write, by kind. */
static uint32_t bus_cnt[7], bus_cnt_dma_runs, bus_cnt_dma_bytes;
static inline void bus_count(uint32_t a, int wr)
{
    const unsigned off = a & 0xFFFF, bank = (a >> 16) & 0x7F;
    int k = 6;
    if (bank < 0x40 && off >= 0x2100 && off < 0x4400) {
        if (off < 0x2140) k = wr ? 0 : 1;
        else if (off < 0x2180) k = 2;
        else if (off < 0x2184) k = 3;
        else if (off < 0x4300) k = 4;
        else k = 5;
    }
    bus_cnt[k]++;
}

uint8_t snes_read(uint32_t a)
{
    if (snes_now_us) bus_count(a, 0);
    snes_clk += access_clk(a);
    const unsigned off = a & 0xFFFF;
    if (off >= 0x2100 && off < 0x4400 && ((a >> 16) & 0x7F) < 0x40) {
        S.io_idx = (S.io_idx + 1) % 6;
        S.io_log[S.io_idx] = (uint16_t)off;
    }
    return raw_read(a);
}

void snes_write(uint32_t a, uint8_t v)
{
    if (snes_now_us) bus_count(a, 1);
    snes_clk += access_clk(a);
    raw_write(a, v);
}

/* ------------------------------------------------------------------ the PPU registers */
static inline uint16_t vaddr(uint16_t a)
{
    switch ((S.vmain >> 2) & 3) {
    case 0: return a;
    case 1: return (a & 0xFF00) | ((a & 0x1F) << 3) | ((a >> 5) & 7);
    case 2: return (a & 0xFE00) | ((a & 0x3F) << 3) | ((a >> 6) & 7);
    default: return (a & 0xFC00) | ((a & 0x7F) << 3) | ((a >> 7) & 7);
    }
}
static const uint16_t vmstep[4] = { 1, 32, 128, 128 };

static void vprefetch(void)
{
    uint32_t ba = ((uint32_t)vaddr(S.vmaddr & 0x7FFF) << 1) & 0xFFFF;
    S.vmpre = (uint16_t)(S.vram[ba] | (S.vram[ba + 1] << 8));
}
static void vwrite(int hi, uint8_t v)
{
    ppu_flush_pending();
    uint32_t ba = ((uint32_t)vaddr(S.vmaddr & 0x7FFF) << 1) & 0xFFFF;
    S.vram[ba + hi] = v;
    ppu_vram_dirty((uint16_t)(ba + hi));
    if (((S.vmain & 0x80) != 0) == hi) S.vmaddr = (uint16_t)(S.vmaddr + vmstep[S.vmain & 3]);
}
static int16_t sign13(unsigned v) { v &= 0x1FFF; return (int16_t)(v & 0x1000 ? v - 0x2000 : v); }

void snes_ppu_write(uint16_t o, uint8_t v)
{
#ifdef SNES_TRACE
    if (snes_trace.ppu) snes_trace.ppu(o, v);
#endif
    switch (o) {
    case 0x2100: S.inidisp = v; break;
    case 0x2101: S.obsel = v; break;
    case 0x2102: ppu_flush_pending(); S.oamaddr_reload = (uint16_t)((S.oamaddr_reload & 0x200) | (v << 1)); S.oamaddr = S.oamaddr_reload; break;
    case 0x2103: ppu_flush_pending(); S.oamaddr_reload = (uint16_t)((S.oamaddr_reload & 0x1FE) | ((v & 1) << 9)); S.oamaddr = S.oamaddr_reload; S.oamrot = (uint8_t)(v >> 7); break;
    case 0x2104:
        ppu_flush_pending();
        if (S.oamaddr >= 0x200) S.oam[0x200 + (S.oamaddr & 0x1F)] = v;
        else if (!(S.oamaddr & 1)) S.oam_latch = v;
        else { S.oam[S.oamaddr - 1] = S.oam_latch; S.oam[S.oamaddr] = v; }
        S.oamaddr = (S.oamaddr + 1) & 0x3FF;
        break;
    case 0x2105: S.bgmode = v; break;
    case 0x2106: S.mosaic = v; break;
    case 0x2107: case 0x2108: case 0x2109: case 0x210A: S.sc[o - 0x2107] = v; break;
    case 0x210B: S.nba[0] = (uint16_t)((v & 15) << 13); S.nba[1] = (uint16_t)((v >> 4) << 13); break;
    case 0x210C: S.nba[2] = (uint16_t)((v & 15) << 13); S.nba[3] = (uint16_t)((v >> 4) << 13); break;
    case 0x210D: case 0x210F: case 0x2111: case 0x2113: {
        int n = (o - 0x210D) >> 1;
        if (n == 0) { S.m7hofs = sign13(((unsigned)v << 8) | S.m7_latch); S.m7_latch = v; }
        S.hofs[n] = (uint16_t)(((unsigned)v << 8) | (S.bgofs_latch & 0xF8) | ((S.hofs[n] >> 8) & 7));    /* all 16 bits kept: the next write takes bits 8 to 10 of this one; the picture uses the low 10 */
        S.bgofs_latch = v;
        break;
    }
    case 0x210E: case 0x2110: case 0x2112: case 0x2114: {
        int n = (o - 0x210E) >> 1;
        if (n == 0) { S.m7vofs = sign13(((unsigned)v << 8) | S.m7_latch); S.m7_latch = v; }
        S.vofs[n] = (uint16_t)((((unsigned)v << 8) | S.bgofs_latch) & 0x3FF);
        S.bgofs_latch = v;
        break;
    }
    case 0x2115: S.vmain = v; break;
    case 0x2116: S.vmaddr = (uint16_t)((S.vmaddr & 0xFF00) | v); vprefetch(); break;
    case 0x2117: S.vmaddr = (uint16_t)((S.vmaddr & 0x00FF) | (v << 8)); vprefetch(); break;
    case 0x2118: vwrite(0, v); break;
    case 0x2119: vwrite(1, v); break;
    case 0x211A: S.m7sel = v; break;
    case 0x211B: S.m7a = (int16_t)(((unsigned)v << 8) | S.m7_latch); S.m7_latch = v; break;
    case 0x211C: S.m7b = (int16_t)(((unsigned)v << 8) | S.m7_latch); S.m7_latch = v;
        S.mpy = (int32_t)S.m7a * (int8_t)v; break;
    case 0x211D: S.m7c = (int16_t)(((unsigned)v << 8) | S.m7_latch); S.m7_latch = v; break;
    case 0x211E: S.m7d = (int16_t)(((unsigned)v << 8) | S.m7_latch); S.m7_latch = v; break;
    case 0x211F: S.m7x = sign13(((unsigned)v << 8) | S.m7_latch); S.m7_latch = v; break;
    case 0x2120: S.m7y = sign13(((unsigned)v << 8) | S.m7_latch); S.m7_latch = v; break;
    case 0x2121: S.cgadd = v; S.cgflip = 0; break;
    case 0x2122:
        if (!S.cgflip) { S.cglatch = v; S.cgflip = 1; }
        else {
            S.cgram[S.cgadd * 2] = S.cglatch; S.cgram[S.cgadd * 2 + 1] = v & 0x7F;
            ppu_cgram_write(S.cgadd);
            S.cgadd++; S.cgflip = 0;
        }
        break;
    case 0x2123: S.w12sel = v; break;
    case 0x2124: S.w34sel = v; break;
    case 0x2125: S.wobjsel = v; break;
    case 0x2126: S.wh0 = v; break;
    case 0x2127: S.wh1 = v; break;
    case 0x2128: S.wh2 = v; break;
    case 0x2129: S.wh3 = v; break;
    case 0x212A: S.wbglog = v; break;
    case 0x212B: S.wobjlog = v; break;
    case 0x212C: S.tm = v; break;
    case 0x212D: S.ts = v; break;
    case 0x212E: S.tmw = v; break;
    case 0x212F: S.tsw = v; break;
    case 0x2130: S.cgwsel = v; break;
    case 0x2131: S.cgadsub = v; break;
    case 0x2132: {
        uint8_t c = v & 31;
        if (v & 0x20) S.fixr = c;
        if (v & 0x40) S.fixg = c;
        if (v & 0x80) S.fixb = c;
        break;
    }
    case 0x2133: S.setini = v; break;
    case 0x2140: case 0x2141: case 0x2142: case 0x2143: spc_sync(); spc_port_write(o & 3, v); break;
    case 0x2180:
#ifdef SNES_TRACE
        if (snes_trace.wport) snes_trace.wport(S.wmadd, v);
#endif
        S.wram[S.wmadd & 0x1FFFF] = v; S.wmadd = (S.wmadd + 1) & 0x1FFFF; break;
    case 0x2181: S.wmadd = (S.wmadd & 0x1FF00) | v; break;
    case 0x2182: S.wmadd = (S.wmadd & 0x100FF) | ((uint32_t)v << 8); break;
    case 0x2183: S.wmadd = (S.wmadd & 0x0FFFF) | ((uint32_t)(v & 1) << 16); break;
    default:
        if (o >= 0x2144 && o < 0x2180) { spc_sync(); spc_port_write(o & 3, v); }
        break;
    }
}

uint8_t snes_ppu_read(uint16_t o)
{
    switch (o) {
    case 0x2134: return (uint8_t)S.mpy;
    case 0x2135: return (uint8_t)(S.mpy >> 8);
    case 0x2136: return (uint8_t)(S.mpy >> 16);
    case 0x2137: S.hcount = (uint16_t)(S.line_clk / 4); S.vcount = (uint16_t)((S.line + 1) % 262); return 0;
    case 0x2138: {
        uint8_t v = S.oamaddr >= 0x200 ? S.oam[0x200 + (S.oamaddr & 0x1F)] : S.oam[S.oamaddr];
        S.oamaddr = (S.oamaddr + 1) & 0x3FF;
        return v;
    }
    case 0x2139: case 0x213A: {
        int hi = o == 0x213A;
        uint8_t v = hi ? (uint8_t)(S.vmpre >> 8) : (uint8_t)S.vmpre;
        if (((S.vmain & 0x80) != 0) == hi) { vprefetch(); S.vmaddr = (uint16_t)(S.vmaddr + vmstep[S.vmain & 3]); }   /* the buffer is refilled from the address before the step */
        return v;
    }
    case 0x213B: {
        uint8_t v = S.cgram[S.cgadd * 2 + S.cgflip];
        if (S.cgflip) S.cgadd++;
        S.cgflip ^= 1;
        return v;
    }
    case 0x213C: { S.ophct_flip ^= 1; return S.ophct_flip ? (uint8_t)S.hcount : (uint8_t)(S.hcount >> 8 & 1); }
    case 0x213D: { S.opvct_flip ^= 1; return S.opvct_flip ? (uint8_t)S.vcount : (uint8_t)(S.vcount >> 8 & 1); }
    case 0x213E: return 0x01;
    case 0x213F: S.ophct_flip = S.opvct_flip = 0; return 0x03;
    case 0x2180: { uint8_t v = S.wram[S.wmadd & 0x1FFFF]; S.wmadd = (S.wmadd + 1) & 0x1FFFF; return v; }
    default:
        if (o >= 0x2140 && o < 0x2180) { spc_sync(); return spc_port_read(o & 3); }
        return 0;
    }
}

/* ------------------------------------------------------------------ DMA and HDMA */
static const uint8_t dma_pat[8][4] = { {0,0,0,0}, {0,1,0,1}, {0,0,0,0}, {0,0,1,1}, {0,1,2,3}, {0,1,0,1}, {0,0,0,0}, {0,0,1,1} };
static const uint8_t dma_len[8] = { 1, 2, 2, 4, 4, 4, 2, 4 };

static void dma_unit(snes_dma_t *d, uint32_t abus, int to_b, int idx)
{
    uint16_t b = (uint16_t)(0x2100u + ((d->bbad + dma_pat[d->dmap & 7][idx & 3]) & 0xFFu));
    if (to_b) {
        uint8_t v = raw_read(abus);
        if (b != 0x2180 || 1) {
            if (b < 0x2200 && b >= 0x2100) snes_ppu_write(b, v);
        }
    } else {
        uint8_t v = (b >= 0x2100 && b < 0x2200) ? snes_ppu_read(b) : 0;
        raw_write(abus, v);
    }
}

/* the bytes of a DMA from plain memory (ROM, RAM, cart RAM) as a pointer, when the count bytes from abus are one run in memory and stay in the bank; else NULL */
static const uint8_t *dma_src(uint32_t abus, uint32_t count)
{
    if (count > 0x10000 - (abus & 0xFFFF)) return NULL;
    const uint8_t *p = map_ptr(abus);
    if (!p || map_ptr(abus + count - 1) != p + count - 1) return NULL;
    return p;
}

static void run_dma(uint8_t mask)
{
    for (int c = 0; c < 8; c++) {
        if (!(mask & (1 << c))) continue;
        snes_dma_t *d = &S.dma[c];
        const int to_b = !(d->dmap & 0x80);
        uint32_t count = d->das ? d->das : 0x10000;
        uint16_t a = d->a1t;
        int idx = 0;
        snes_clk += 8;
#ifdef SNES_TRACE
        if (snes_trace.dma) snes_trace.dma(c, to_b, ((uint32_t)d->a1b << 16) | a, d->bbad, count);
#endif
        bus_cnt_dma_runs++; bus_cnt_dma_bytes += count;
        /* the fast path: memory to a PPU register, the A-bus address counting up. The bytes are read from the pointer (no map lookup for each byte), and the
         * VRAM ports go straight to vwrite; the Super FX's cart RAM (the sprite and tile data it made) is the main source on a Super FX cart. */
        if (to_b && !(d->dmap & 0x18) && d->bbad < 0x80) {
            const uint32_t abus = ((uint32_t)d->a1b << 16) | a;
            const uint8_t *src = dma_src(abus, count);
            if (src) {
                if (gsu_tab_off && src >= S.sram && src < S.sram + sizeof S.sram) gsu_sync(0);
                const uint8_t *pat = dma_pat[d->dmap & 7];
                const unsigned b0 = 0x2100u + d->bbad;
                if (b0 == 0x2118 && (d->dmap & 7) == 1 && (S.vmain & 0x8F) == 0x80 && !(count & 1)) {     /* the usual VRAM copy: words, step 1, no remap */
                    ppu_flush_pending();
                    for (uint32_t i = 0; i < count; i += 2) {
                        const uint32_t ba = ((uint32_t)(S.vmaddr & 0x7FFF) << 1);
                        S.vram[ba] = src[i]; S.vram[ba + 1] = src[i + 1];
                        ppu_vram_dirty((uint16_t)ba);              /* the two bytes are in one group of the tile caches */
                        S.vmaddr = (uint16_t)(S.vmaddr + 1);
                    }
                } else
                for (uint32_t i = 0; i < count; i++) {
                    const unsigned reg = 0x2100u + ((d->bbad + pat[i & 3]) & 0xFFu);
                    const uint8_t v = src[i];
                    if (reg == 0x2118) vwrite(0, v);
                    else if (reg == 0x2119) vwrite(1, v);
                    else if (reg < 0x2200) snes_ppu_write((uint16_t)reg, v);
                }
                snes_clk += 8 * (int)count;
                d->a1t = (uint16_t)(a + count);
                d->das = 0;
                continue;
            }
        }
        while (count--) {
            dma_unit(d, ((uint32_t)d->a1b << 16) | a, to_b, idx++);
            if (!(d->dmap & 0x08)) a = (uint16_t)((d->dmap & 0x10) ? a - 1 : a + 1);
            snes_clk += 8;
        }
        d->a1t = a;
        d->das = 0;
    }
}

static void hdma_init_ch(int c)
{
    snes_dma_t *d = &S.dma[c];
    d->active = 0;
    if (!(S.hdmaen & (1 << c))) return;
    d->tbl = d->a1t;
    d->line = raw_read(((uint32_t)d->a1b << 16) | d->tbl++);
    if (d->dmap & 0x40) {
        d->ind = raw_read(((uint32_t)d->a1b << 16) | d->tbl++);
        d->ind |= (uint16_t)(raw_read(((uint32_t)d->a1b << 16) | d->tbl++) << 8);
    }
    d->active = d->line != 0;
    d->doit = 1;
}
void snes_hdma_init(void)
{
    for (int c = 0; c < 8; c++) hdma_init_ch(c);
}
void snes_hdma_line(void)
{
    for (int c = 0; c < 8; c++) {
        snes_dma_t *d = &S.dma[c];
        if (!d->active || !(S.hdmaen & (1 << c))) continue;
        if (d->doit) {
            const int n = dma_len[d->dmap & 7];
            for (int i = 0; i < n; i++) {
                uint32_t src;
                if (d->dmap & 0x40) { src = ((uint32_t)d->dasb << 16) | d->ind; d->ind++; }
                else { src = ((uint32_t)d->a1b << 16) | d->tbl; d->tbl++; }
                dma_unit(d, src, 1, i);
            }
            snes_clk += 8 + 8 * n;
        }
        d->line = (uint8_t)((d->line & 0x80) | ((d->line - 1) & 0x7F));
        d->doit = (d->line & 0x80) != 0;
        if ((d->line & 0x7F) == 0) {
            d->line = raw_read(((uint32_t)d->a1b << 16) | d->tbl++);
            if (d->dmap & 0x40) {
                d->ind = raw_read(((uint32_t)d->a1b << 16) | d->tbl++);
                d->ind |= (uint16_t)(raw_read(((uint32_t)d->a1b << 16) | d->tbl++) << 8);
            }
            if (d->line == 0) d->active = 0;
            d->doit = 1;
        }
    }
}

/* ------------------------------------------------------------------ the CPU registers ($4200..$437F) */
static uint8_t cpu_reg_read(uint16_t o)
{
    if (o >= 0x4300) {
        snes_dma_t *d = &S.dma[(o >> 4) & 7];
        switch (o & 15) {
        case 0: return d->dmap; case 1: return d->bbad;
        case 2: return (uint8_t)d->a1t; case 3: return (uint8_t)(d->a1t >> 8); case 4: return d->a1b;
        case 5: return (uint8_t)d->das; case 6: return (uint8_t)(d->das >> 8); case 7: return d->dasb;
        case 8: return (uint8_t)d->a2a; case 9: return (uint8_t)(d->a2a >> 8);
        case 10: return d->ntrl;
        default: return d->unused;
        }
    }
    switch (o) {
    case 0x4210: { uint8_t v = (uint8_t)((S.nmiflag << 7) | 0x02); S.nmiflag = 0; return v; }
    case 0x4211: { uint8_t v = (uint8_t)(S.timeup << 7); S.timeup = 0; S.irq_pending = gsu_irq_line() | (S.sa1 ? sa1_irq_line() : 0); return v; }
    case 0x4212: return (uint8_t)((S.vblank ? 0x80 : 0) | (S.line_clk >= 1096 ? 0x40 : 0) | S.joybusy);
    case 0x4213: return 0xC0;
    case 0x4214: return (uint8_t)S.rddiv;
    case 0x4215: return (uint8_t)(S.rddiv >> 8);
    case 0x4216: return (uint8_t)S.rdmpy;
    case 0x4217: return (uint8_t)(S.rdmpy >> 8);
    case 0x4218: return (uint8_t)S.joyauto1;
    case 0x4219: return (uint8_t)(S.joyauto1 >> 8);
    case 0x421A: return (uint8_t)S.joyauto2;
    case 0x421B: return (uint8_t)(S.joyauto2 >> 8);
    default: return 0;
    }
}

static void cpu_reg_write(uint16_t o, uint8_t v)
{
#ifdef SNES_TRACE
    if (snes_trace.reg) snes_trace.reg(o, v);
#endif
    if (o >= 0x4300) {
        snes_dma_t *d = &S.dma[(o >> 4) & 7];
        switch (o & 15) {
        case 0: d->dmap = v; break; case 1: d->bbad = v; break;
        case 2: d->a1t = (uint16_t)((d->a1t & 0xFF00) | v); break;
        case 3: d->a1t = (uint16_t)((d->a1t & 0x00FF) | (v << 8)); break;
        case 4: d->a1b = v; break;
        case 5: d->das = (uint16_t)((d->das & 0xFF00) | v); break;
        case 6: d->das = (uint16_t)((d->das & 0x00FF) | (v << 8)); break;
        case 7: d->dasb = v; break;
        case 8: d->a2a = (uint16_t)((d->a2a & 0xFF00) | v); break;
        case 9: d->a2a = (uint16_t)((d->a2a & 0x00FF) | (v << 8)); break;
        case 10: d->ntrl = v; break;
        default: d->unused = v; break;
        }
        return;
    }
    switch (o) {
    case 0x4200:
        if (!(S.nmitimen & 0x80) && (v & 0x80) && S.nmiflag) S.nmi_pending = 1;
        S.nmitimen = v;
        if ((v & 0x30) == 0) { S.irq_pending = gsu_irq_line() | (S.sa1 ? sa1_irq_line() : 0); S.timeup = 0; }
        break;
    case 0x4202: S.wrmpya = v; break;
    case 0x4203: S.wrmpyb = v; S.rdmpy = (uint16_t)(S.wrmpya * v); S.rddiv = v; break;
    case 0x4204: S.wrdiv = (uint16_t)((S.wrdiv & 0xFF00) | v); break;
    case 0x4205: S.wrdiv = (uint16_t)((S.wrdiv & 0x00FF) | (v << 8)); break;
    case 0x4206:
        if (v) { S.rddiv = (uint16_t)(S.wrdiv / v); S.rdmpy = (uint16_t)(S.wrdiv % v); }
        else { S.rddiv = 0xFFFF; S.rdmpy = S.wrdiv; }
        break;
    case 0x4207: S.htime = (uint16_t)((S.htime & 0x100) | v); break;
    case 0x4208: S.htime = (uint16_t)((S.htime & 0xFF) | ((v & 1) << 8)); break;
    case 0x4209: S.vtime = (uint16_t)((S.vtime & 0x100) | v); break;
    case 0x420A: S.vtime = (uint16_t)((S.vtime & 0xFF) | ((v & 1) << 8)); break;
    case 0x420B: S.mdmaen = v;
        if (snes_now_us) { uint32_t a = snes_now_us(); run_dma(v); acc_dma += snes_now_us() - a; }
        else run_dma(v);
        break;
    case 0x420C: {
        /* A channel that is switched on during the picture is set up at once (the table address and the first line count are read): the game of
         * Yoshi's Island writes HDMAEN a few lines after the top of the frame and the scroll of its layers comes from these tables */
        const uint8_t nw = (uint8_t)(v & ~S.hdmaen);
        S.hdmaen = v;
        if (S.line > 0 && S.line < S.lines) for (int c = 0; c < 8; c++) if (nw & (1 << c)) hdma_init_ch(c);
        break;
    }
    case 0x420D: S.memsel = v; snes_map_build(); break;
    default: break;
    }
}

/* ------------------------------------------------------------------ the machine */
void snes_bus_reset(void)
{
    memset(S.wram, 0, sizeof S.wram);
    memset(S.vram, 0, sizeof S.vram);
    ppu_vram_dirty_all();
    memset(S.oam, 0, sizeof S.oam);
    memset(S.cgram, 0, sizeof S.cgram);
    memset(S.dma, 0xFF, sizeof S.dma);
    for (int c = 0; c < 8; c++) { S.dma[c].active = 0; S.dma[c].doit = 0; }
    S.inidisp = 0x80; S.obsel = S.bgmode = S.mosaic = S.setini = 0;
    S.tm = S.ts = S.tmw = S.tsw = 0;
    S.nmitimen = S.hdmaen = S.mdmaen = S.memsel = 0;
    S.htime = S.vtime = 0x1FF;
    S.nmiflag = S.timeup = S.joybusy = 0;
    S.irq_pending = S.nmi_pending = 0;
    S.joyshift1 = S.joyshift2 = 0xFFFF;
    S.joyauto1 = S.joyauto2 = 0;
    S.line = 0; S.line_clk = 0; S.frames = 0;
    S.lines = 224; S.vblank = 0;
    S.vmain = 0; S.vmaddr = 0; S.oamaddr = S.oamaddr_reload = 0; S.cgadd = 0; S.cgflip = 0;
    S.wmadd = 0;
    S.rddiv = 0; S.rdmpy = 0; S.wrdiv = 0xFFFF; S.wrmpya = 0xFF;
    ppu_reset();
    if (S.gsu) gsu_reset(S.sram_size);
    if (S.sa1) sa1_reset();
    if (dsp77_ready()) dsp77_reset();
    snes_map_build();
}

static int rs_line = -1, rs_ia = -1;              /* a frame that a breakpoint stopped: the line, and the IRQ clock still to come in it (-1 none) */
void snes_reset(void)
{
    rs_line = -1; cpu_dbg_clear_stop();
    if (!S.rom) return;
    snes_bus_reset();
    spc_reset();
    snes_clk = 0; spc_done = 0; spc_lead = 0; n_port = n_port_prev = 0; gsu_done = 0; dsp_done = 0;
    cpu_reset();
}

#define now_us snes_now_us
static uint32_t avg_part[5];                     /* the parts of the PPU (layers, sprites, windows, compose, mix): a drawn frame, in microseconds */
static uint32_t avg_mi[3][3];                    /* ARM instructions, cycles and the event's count of a timed frame, by part (CPU, sound, PPU) */
static uint32_t avg_ev[3][3];                    /* event k: by part */
static uint32_t avg_bus[7], avg_dma_runs, avg_dma_bytes;
static uint32_t avg_frame, avg_ppu, avg_spc, avg_cpu, avg_dma, avg_hdma, avg_instr, avg_gsu, avg_gsu_i;
/* The timer read costs about 6 us on the Pi, and a frame reads it 3 times a line (more inside the PPU): timing every frame would take a third of the frame.
 * So one frame of 7 is timed (`timed`); `now_us` is the clock in that frame and NULL in the others. The cost of one read is measured at the start of
 * a timed frame and taken off each part (every part holds one read of every line). */
static uint32_t (*clock_fn)(void);
void snes_set_clock(uint32_t (*f)(void)) { clock_fn = f; now_us = f; }
void snes_set_meter(void (*r)(uint32_t *), void (*e)(int)) { meter_fn = r; meter_ev_fn = e; }

static int cpu_pc24(void) { uint32_t pc; int fl; cpu_info(&pc, &fl); return (int)pc; }
void snes_frame(uint16_t pad1, uint16_t pad2, int render) { snes_frame_break(pad1, pad2, render, 0); }

/* The clock (in the line) at which the V/H-IRQ comparator fires in the line L, or -1. The V counter: line 0 of the loop is the first picture line = V 1 (V 0 is the line before it, here L 261); the NMI is at V 225. */
static int irq_time(int L)
{
    const int m = (S.nmitimen >> 4) & 3, vc = (L + 1) % 262;
    if (m == 2 && vc == S.vtime) return 14;
    if (m == 1 || (m == 3 && vc == S.vtime)) {
        if (S.htime > 339) return -1;
        const int t = S.htime * 4 + 14;
        return t < LINE_CLK ? t : LINE_CLK - 1;
    }
    return -1;
}

/* One frame. brk 0: plain frame (a breakpoint does not stop it; a frame that a breakpoint stopped is finished). brk 1: the CPU runs on the debug path while a
 * breakpoint is armed; it returns the 24-bit address of the instruction that it stopped on, and the next call goes on with the same frame. -1: the frame is done. */
int snes_frame_break(uint16_t pad1, uint16_t pad2, int render, int brk)
{
    if (!S.rom) return -1;
    const int resume = rs_line >= 0, dbg = brk && cpu_nbp > 0;
    const int timed = clock_fn && !resume && !dbg && (S.frames % 7) == 0;   /* 7 and not 8: it must not stay on the frames a picture is (never) made in */
    now_us = timed ? clock_fn : NULL;
    uint32_t rc10 = 0;                             /* the cost of one clock read, in tenths of a microsecond */
    if (timed) { const uint32_t r0 = clock_fn(); for (int i = 0; i < 64; i++) (void)clock_fn(); rc10 = (clock_fn() - r0) * 10 / 65; }
    const uint32_t t_start = timed ? clock_fn() : 0;
    uint32_t t_ppu = 0, t_cpu = 0, t_hdma = 0, n_instr = 0, n_hl = 0, t_gsu = 0;
    const uint32_t gsu_i0 = gsu_instr_count();
    uint32_t m_part[3][3] = {{0}}, m_prev[3] = {0, 0, 0};          /* by part (CPU, sound, PPU): instructions, the event, cycles */
    const int ev_k = (int)((S.frames / 7) % 3);
    if (timed && meter_fn) { if (meter_ev_fn) meter_ev_fn(ev_k); meter_fn(m_prev); }
    uint32_t t_prev = t_start;                     /* the end of the last part: the CPU part of a line is the time from here to the start of the sound */
    memset(bus_cnt, 0, sizeof bus_cnt); bus_cnt_dma_runs = bus_cnt_dma_bytes = 0;
    acc_dma = 0; acc_gsu = n_gsu_sync = 0; acc_spc = n_spc_sync = 0; acc_spc_m[0] = acc_spc_m[1] = acc_spc_m[2] = 0;
    S.joy1 = pad1; S.joy2 = pad2;
    S.lines = (S.setini & 4) ? 239 : 224;
    int cont = resume;                             /* the first line of a resumed frame: its start was done */
    /* The sound follows the clock of the speakers, not the clock of the frames: when a frame takes longer than 1/60 s (Doom on the Pi Zero W) the ring runs dry
     * and the music slows with the game. When the output has less than two frames queued, the sound CPU and the DSP run up to three frames more; spc_done counts
     * this lead, so the CPU's own syncs run the sound only when the CPU's clock passes the lead. The sound then keeps the time of the speakers while the game
     * is slow. The lead is held under 2 seconds (the game's sound commands reach the sound CPU that late at most). */
    /* A game that talks to the sound CPU byte by byte (the upload of the music at boot or between scenes: Super Mario Kart, Yoshi's Island) needs the answer
     * of each byte at once. With a lead, each answer waits until the CPU's clock passes the lead: the upload took seconds of black screen. More than
     * PORT_BUSY port accesses in the last frame is such a talk: no lead, and the lead already run is dropped (the sound CPU keeps the cycles it ran). */
    if (!resume) {
        n_port_prev = n_port; n_port = 0;
    }
    if (!resume && n_port_prev > 0) {
        if (spc_lead > 0) { spc_done -= spc_lead; spc_lead = 0; }
    } else if (!resume) {
        const int q = snes_audio_queued();
        if (q >= 0 && q < 1066 && spc_done < 65 * 262 * 120) {
            int want = (1066 - q) * 32;                    /* sound cycles: 32 for each sample */
            if (want > 3 * 65 * 262) want = 3 * 65 * 262;      /* a frame that took 50 ms makes up its sound in one go */
            const uint32_t t0 = snes_now_us ? snes_now_us() : 0;
            const int adv = spc_run(want);
            spc_done += adv;
            spc_lead += adv;
            if (snes_now_us) { acc_spc += snes_now_us() - t0; n_spc_sync++; }      /* counted as sound time in the debug line */
        }
    }
    for (int L = resume ? rs_line : 0; L < 262; L++) {
        int ia = -1;
        if (cont) ia = rs_ia, rs_line = -1;
        else {
        S.line = L;
        S.line_clk = 0;
        if (L == 0) {
            ppu_rec_frame_begin(!dbg && !resume);
            S.vblank = 0; S.nmiflag = 0; S.joybusy = 0;
            snes_hdma_init();
        } else if (L == S.lines) {
            ppu_flush_pending();
            if (!(S.inidisp & 0x80)) S.oamaddr = S.oamaddr_reload;
            S.vblank = 1; S.nmiflag = 1;
            if (S.nmitimen & 0x80) S.nmi_pending = 1;
            if (S.nmitimen & 1) { S.joyauto1 = S.joy1; S.joyauto2 = S.joy2; S.joyshift1 = S.joyshift2 = 0xFFFF; S.joybusy = 1; }   /* the auto-read empties the pads' shift registers: a manual $4016 read without a new strobe gives 1s (Doom tests this to tell a pad from a mouse) */
        } else if (L == S.lines + 3) {
            S.joybusy = 0;
        }
        if (L < S.lines) {
            if (S.hdmaen) {
                if (timed) { uint32_t a = now_us(); snes_hdma_line(); t_hdma += now_us() - a; n_hl++; }
                else snes_hdma_line();
            }
        }
        /* IRQ: V, H or both */
        ia = irq_time(L);
        /* The line: the CPU runs the whole line. The sound CPU and the Super FX do not run here: each follows the CPU when the CPU touches it (spc_sync,
         * gsu_sync), and catches up now and then (below). The IRQ fires when the clock passes its time. */
        }
        const int end = LINE_CLK;
        if (!cont) {
        S.line_clk = 0;
        if (ia >= end) ia = -1;
        }
        cont = 0;
        const uint32_t sp0 = acc_spc, sm0[3] = { acc_spc_m[0], acc_spc_m[1], acc_spc_m[2] }, gs0 = acc_gsu;
        if (dbg) {
            if (ia >= 0) {
                n_instr += (uint32_t)cpu_run_dbg(ia, 0);
                if (cpu_dbg_hit) { ppu_flush_pending(); rs_line = L; rs_ia = ia; return cpu_pc24(); }
                S.irq_pending = 1; S.timeup = 1;
            }
            n_instr += (uint32_t)cpu_run_dbg(end, 0);
            if (cpu_dbg_hit) { ppu_flush_pending(); rs_line = L; rs_ia = -1; return cpu_pc24(); }
        } else {
            if (ia >= 0) {
                n_instr += (uint32_t)cpu_run(ia); S.irq_pending = 1; S.timeup = 1;
                /* The IRQ handler may write HTIME (or VTIME, $4200) in the same line, and the new time may still be ahead of the clock (Doom: HTIME $60, then $F8,
                 * then WAI): the comparator then fires again in this line. Run the rest of the line in slices and fire at the slice end when the new time fell inside. */
                int fired = ia;
                while (snes_clk < end) {
                    const int from = snes_clk, to = from + 96 < end ? from + 96 : end;
                    n_instr += (uint32_t)cpu_run(to);
                    const int ib = irq_time(L);
                    if (ib > from && ib <= snes_clk && ib != fired) { S.irq_pending = 1; S.timeup = 1; fired = ib; }
                }
            } else n_instr += (uint32_t)cpu_run(end);
        }
        S.line_clk = 0; snes_clk -= end;
        if (S.sa1) sa1_line_end(L);
        if (S.gsu && gsu_go() && (cpu_waiting || (L + 1) % GSU_LAG_LINES == 0 || L == 261))
            gsu_sync_pos((uint32_t)(L + 1) * LINE_CLK + (uint32_t)(snes_clk > 0 ? snes_clk : 0), 1);
        if (S.dsp && L == 261 && dsp77_ready() && !dsp77_idle())            /* a chip that computes catches up at the end of the frame */
            dsp_sync_pos((uint32_t)(L + 1) * LINE_CLK + (uint32_t)(snes_clk > 0 ? snes_clk : 0));
        if (((L + 1) % SPC_LAG_LINES) == 0 || L == 261)                  /* the sound CPU catches up now and then (the audio comes from it) */
            spc_sync_pos((uint32_t)(L + 1) * LINE_CLK + (uint32_t)(snes_clk > 0 ? snes_clk : 0));
        if (now_us) {
            const uint32_t b = now_us();
            uint32_t mb[3] = {0, 0, 0}, mc[3] = {0, 0, 0};
            if (meter_fn) meter_fn(mb);
            if (L < S.lines && render) ppu_rec_line(L);
            const uint32_t c = now_us();
            if (meter_fn) meter_fn(mc);
            const uint32_t sp_line = acc_spc - sp0;
            const uint32_t cpu_part = b - t_prev, gs_line = acc_gsu - gs0, others = sp_line + gs_line;
            t_cpu += cpu_part > others ? cpu_part - others : 0;
            t_gsu += gs_line; t_ppu += c - b; t_prev = c;
            for (int i = 0; i < 3; i++) {                                /* the CPU part is what is left of the line before the PPU */
                const uint32_t sl = acc_spc_m[i] - sm0[i], cp = mb[i] - m_prev[i];
                m_part[0][i] += cp > sl ? cp - sl : 0; m_part[1][i] += sl; m_part[2][i] += mc[i] - mb[i]; m_prev[i] = mc[i];
            }
        } else if (L < S.lines && render) ppu_rec_line(L);
    }
    ppu_flush_pending();
    gsu_done -= 262 * LINE_CLK;
    if (S.sa1) sa1_frame_end();
    dsp_done -= 262 * LINE_CLK;
    spc_done -= 262 * 65;                                                // the next frame counts from here
    if (spc_lead > spc_done) spc_lead = spc_done > 0 ? spc_done : 0;
    S.frames++;
    if (timed) {
        const uint32_t over = rc10 * 262 / 10;                 /* the reads in one part over the frame */
        const uint32_t tot = now_us() - t_start;
#define OFF(v, o) ((v) > (o) ? (v) - (o) : 0)
        const uint32_t f = OFF(tot, 2 * over), p = OFF(t_ppu, over), sp = OFF(acc_spc, n_spc_sync * rc10 / 10), c = OFF(t_cpu, over), gs = OFF(t_gsu, n_gsu_sync * rc10 / 10);
        /* a sample every 8 frames: the average moves by half of the difference; the first sample is taken as it is */
        const int first = avg_frame == 0;
#define AVG(a, v) ((a) = first ? (v) : (uint32_t)((int32_t)(a) + ((int32_t)(v) - (int32_t)(a)) / 2))
        AVG(avg_frame, f); AVG(avg_spc, sp); AVG(avg_cpu, OFF(c, gs)); AVG(avg_gsu, gs); AVG(avg_dma, acc_dma); AVG(avg_hdma, OFF(t_hdma, n_hl * rc10 / 10));
#undef AVG
        /* the PPU is averaged over the frames a picture was made in: a drawn frame costs this much (the frames with no picture cost none) */
        if (render) {
            avg_ppu = avg_ppu ? (uint32_t)((int32_t)avg_ppu + ((int32_t)p - (int32_t)avg_ppu) / 2) : p;
            for (int k = 0; k < 5; k++) {                      /* each part: its sum over the lines of this frame, less one clock read for each lap */
                const uint32_t v = OFF(ppu_us[k], ppu_n[k] * rc10 / 10);
                avg_part[k] = avg_part[k] ? (uint32_t)((int32_t)avg_part[k] + ((int32_t)v - (int32_t)avg_part[k]) / 2) : v;
            }
        }
        for (int k = 0; k < 7; k++) avg_bus[k] = avg_bus[k] ? (uint32_t)((int32_t)avg_bus[k] + ((int32_t)bus_cnt[k] - (int32_t)avg_bus[k]) / 2) : bus_cnt[k];
        avg_dma_runs = (uint32_t)((int32_t)avg_dma_runs + ((int32_t)bus_cnt_dma_runs - (int32_t)avg_dma_runs) / 2);
        avg_dma_bytes = (uint32_t)((int32_t)avg_dma_bytes + ((int32_t)bus_cnt_dma_bytes - (int32_t)avg_dma_bytes) / 2);
        if (meter_fn) {
#define AVM(a, v) ((a) = (a) ? (uint32_t)((int32_t)(a) + ((int32_t)(v) - (int32_t)(a)) / 2) : (v))
            for (int p = 0; p < 3; p++) {
                AVM(avg_mi[p][0], m_part[p][0]); AVM(avg_mi[p][1], m_part[p][2]); AVM(avg_ev[ev_k][p], m_part[p][1]);
            }
#undef AVM
        }
        memset(ppu_us, 0, sizeof ppu_us); memset(ppu_n, 0, sizeof ppu_n);
#undef OFF
    }
    avg_gsu_i = (uint32_t)((int32_t)avg_gsu_i + ((int32_t)(gsu_instr_count() - gsu_i0) - (int32_t)avg_gsu_i) / 8);
    avg_instr = (uint32_t)((int32_t)avg_instr + ((int32_t)n_instr - (int32_t)avg_instr) / 8);   /* the instructions are counted in every frame */
    return -1;
}

/* ------------------------------------------------------------------ the loader and the small API */
static int header_score(const uint8_t *d, size_t len, size_t off, int hi)
{
    if (len < off + 0x40) return -1;
    int sc = 0;
    unsigned sum = d[off + 0x1E] | (d[off + 0x1F] << 8), comp = d[off + 0x1C] | (d[off + 0x1D] << 8);
    if ((sum ^ comp) == 0xFFFF) sc += 4;
    unsigned mm = d[off + 0x15];
    if (mm & 0x20) sc += 1;
    if (((mm & 1) == 1) == hi) sc += 2;
    if ((d[off + 0x3C] | (d[off + 0x3D] << 8)) >= 0x8000) sc += 1;
    int ok = 1;
    for (int i = 0; i < 21; i++) if (d[off + i] < 32 || d[off + i] > 126) ok = 0;
    if (ok) sc += 1;
    return sc;
}

int snes_load(const uint8_t *data, size_t len, const char **why)
{
    static const char *dummy;
    if (!why) why = &dummy;
    if (len % 1024 == 512) { data += 512; len -= 512; }        /* a copier header */
    if (len < 0x8000) { *why = "the file is too small for a SNES ROM"; return -1; }
    if (len > 8u * 1024 * 1024) { *why = "the ROM is bigger than 8 MB"; return -1; }
    uint8_t *copy = malloc(len);
    if (!copy) { *why = "not enough memory for the ROM"; return -1; }
    memcpy(copy, data, len);
    free(S.rom);
    S.rom = copy;
    S.rom_size = (uint32_t)len;
    const int lo = header_score(data, len, 0x7FC0, 0), hi = header_score(data, len, 0xFFC0, 1);
    S.hirom = hi > lo;
    const size_t off = S.hirom ? 0xFFC0 : 0x7FC0;
    memset(&S.info, 0, sizeof S.info);
    for (int i = 0; i < 21; i++) {
        char c = (char)data[off + i];
        S.info.title[i] = (c >= 32 && c < 127) ? c : '?';
    }
    for (int i = 20; i >= 0 && S.info.title[i] == ' '; i--) S.info.title[i] = 0;
    S.info.hirom = S.hirom;
    S.info.rom_size = S.rom_size;
    const unsigned rs = data[off + 0x18];
    S.sram_size = (rs > 0 && rs <= 7) ? (1024u << rs) : 0;
    S.gsu = S.gsu_battery = 0;
    S.sa1 = 0;
    if (!S.hirom && data[off + 0x16] >= 0x13 && data[off + 0x16] <= 0x1A) {      /* a Super FX cartridge: chipset $13-$1A, LoROM header */
        unsigned kb = rs;                                                           /* the RAM: the extended header ($FFBD), else $FFD8, else 64 KB */
        if (data[off + 0x1A] == 0x33 && data[off - 3] > 0) kb = data[off - 3];
        uint32_t ram = (kb > 0 && kb <= 7) ? (1024u << kb) : 65536u;
        if (ram < 32768u) ram = 32768u;
        S.gsu = 1; S.sram_size = ram;
        S.gsu_battery = data[off + 0x16] == 0x15 || data[off + 0x16] == 0x1A;
    }
    if (!S.hirom && !S.gsu && data[off + 0x16] >= 0x32 && data[off + 0x16] <= 0x35) {    /* an SA-1 cartridge: chipset $32-$35, LoROM header; the BW-RAM size is 2^n KB (up to 256 KB) */
        S.sa1 = 1;
        S.sram_size = (rs > 0 && rs <= 8) ? (1024u << rs) : 32768u;
    }
    S.dsp = S.dsp_map = 0;
    dsp77_unload();
    {   /* a DSP cartridge: chipset $03-$05 (DSP, +RAM, +battery). The header does not say which DSP: the title does (DSP-2: Dungeon Master, DSP-3: SD Gundam GX, DSP-4: Top Gear 3000), else DSP-1. [F] */
        const unsigned cs = data[off + 0x16];
        if (cs >= 3 && cs <= 5 && !S.gsu && !S.sa1) {
            S.dsp = 1;
            if (strstr(S.info.title, "DUNGEON MASTER")) S.dsp = 2;
            else if (strstr(S.info.title, "GUNDAM GX")) S.dsp = 3;
            else if (strstr(S.info.title, "TOP GEAR 3000") || strstr(S.info.title, "PLANETS")) S.dsp = 4;
            S.dsp_map = S.hirom ? 2 : (S.dsp == 1 && S.rom_size > 0x100000 ? 1 : 0);
        }
    }
    S.info.dsp = S.dsp; S.info.dsp_fw = 0;
    S.info.sram_size = S.gsu && !S.gsu_battery ? 0 : S.sram_size;
    memset(S.sram, 0, sizeof S.sram);
    S.sram_dirty = 0;
    snes_reset();
    return 0;
}

int snes_dsp_firmware(const uint8_t *a, size_t na, const uint8_t *b, size_t nb, const char **why)
{
    static const char *dummy;
    if (!why) why = &dummy;
    if (!S.dsp) { *why = "this ROM has no DSP chip"; return -1; }
    const int r = b ? dsp77_load(a, na, b, nb, why) : dsp77_load_combined(a, na, why);
    if (r != 0) { dsp77_unload(); S.info.dsp_fw = 0; return -1; }
    S.info.dsp_fw = 1;
    snes_reset();
    return 0;
}

const uint16_t *snes_picture(int *lines) { if (lines) *lines = S.lines; return S.picture; }
const snes_info_t *snes_info(void) { return &S.info; }
uint8_t *snes_sram(uint32_t *size) { if (size) *size = S.gsu && !S.gsu_battery ? 0 : S.sram_size; return S.sram; }
int snes_sram_dirty(void) { return S.sram_dirty && !(S.gsu && !S.gsu_battery); }
void snes_sram_clean(void) { S.sram_dirty = 0; }

void snes_vram_peek(uint16_t addr, uint8_t *out, int n) { for (int i = 0; i < n; i++) out[i] = S.vram[(uint16_t)(addr + i)]; }
void snes_cgram_peek(uint16_t addr, uint8_t *out, int n) { for (int i = 0; i < n; i++) out[i] = S.cgram[(addr + i) & 511]; }

void snes_debug(snes_debug_t *d)
{
    memset(d, 0, sizeof *d);
    cpu_info(&d->pc, &d->flags);
    for (int i = 0; i < 6; i++) d->io[i] = S.io_log[(S.io_idx + 1 + i) % 6];
    spc_info(&d->spc_running, &d->spc_halted, &d->spc_pc);
    for (int i = 0; i < 12; i++) d->cpu_code[i] = raw_read((d->pc - 8 + (uint32_t)i) & 0xFFFFFF);   /* 8 bytes before the PC and 4 after */
    spc_trace(d->trace);
    spc_trace_s(d->trace_s);
    {
        uint8_t regs[8];
        spc_peek(d->spc_pc, d->spc_code, 12, d->port_in, d->port_out, d->timer_out, regs);
        d->spc_ctl = regs[0]; d->spc_tgt[0] = regs[1]; d->spc_tgt[1] = regs[2]; d->spc_tgt[2] = regs[3]; d->spc_en = regs[4]; d->spc_writes = (uint32_t)(regs[5] | (regs[6] << 8) | (regs[7] << 16));
    }
    for (int k = 0; k < 7; k++) d->bus_n[k] = avg_bus[k];
    d->dma_runs = avg_dma_runs; d->dma_bytes = avg_dma_bytes;
    for (int p = 0; p < 3; p++) {
        d->m_instr[p] = avg_mi[p][0]; d->m_cycles[p] = avg_mi[p][1];
        for (int k = 0; k < 3; k++) d->m_ev[k][p] = avg_ev[k][p];
    }
    d->us_bg = avg_part[0]; d->us_obj = avg_part[1]; d->us_win = avg_part[2]; d->us_comp = avg_part[3]; d->us_mix = avg_part[4];
    d->us_frame = avg_frame; d->us_ppu = avg_ppu; d->us_spc = avg_spc;
    d->us_gsu = avg_gsu; d->gsu_instr = avg_gsu_i; d->us_cpu = avg_cpu; d->us_dma = avg_dma; d->us_hdma = avg_hdma; d->instr = avg_instr;
    d->inidisp = S.inidisp; d->tm = S.tm; d->nmitimen = S.nmitimen; d->frames = S.frames;
    memcpy(d->oam, S.oam, sizeof d->oam);
    d->oamrot = S.oamrot; d->oam_reload = S.oamaddr_reload;
    d->bgmode = S.bgmode; d->obsel = S.obsel; d->ts = S.ts;
    for (int i = 0; i < 4; i++) { d->sc[i] = S.sc[i]; d->hofs[i] = S.hofs[i] & 0x3FF; d->vofs[i] = S.vofs[i]; d->nba[i] = S.nba[i]; }
}

/* ------------------------------------------------------------------ the debug API of the carts (docs/api/snes.md) */
/* One byte as the CPU would read it, with no side effect: no latch steps, no flag clears, no clock. Plain memory is read from the map; the registers return the
 * byte that the next read would return; the cart chips and what is not mapped read as 0. */
uint8_t snes_peek8(uint32_t a)
{
    a &= 0xFFFFFF;
    if (!S.rom) return 0;
    const unsigned bank = a >> 16, off = a & 0xFFFF;
    const uint8_t *p = map_ptr(a);
    if (p) return *p;
    if ((bank & 0x7F) >= 0x40) return 0;
    if (off >= 0x2100 && off < 0x2200) {
        switch (off) {
        case 0x2134: return (uint8_t)S.mpy;
        case 0x2135: return (uint8_t)(S.mpy >> 8);
        case 0x2136: return (uint8_t)(S.mpy >> 16);
        case 0x2138: return S.oamaddr >= 0x200 ? S.oam[0x200 + (S.oamaddr & 0x1F)] : S.oam[S.oamaddr];
        case 0x2139: return (uint8_t)S.vmpre;
        case 0x213A: return (uint8_t)(S.vmpre >> 8);
        case 0x213B: return S.cgram[S.cgadd * 2 + S.cgflip];
        case 0x213C: return S.ophct_flip ? (uint8_t)(S.hcount >> 8 & 1) : (uint8_t)S.hcount;     /* the byte of the next read */
        case 0x213D: return S.opvct_flip ? (uint8_t)(S.vcount >> 8 & 1) : (uint8_t)S.vcount;
        case 0x213E: return 0x01;
        case 0x213F: return 0x03;
        case 0x2180: return S.wram[S.wmadd & 0x1FFFF];
        default: return 0;
        }
    }
    if (off >= 0x2140 && off < 0x2180) return 0;                       /* the sound ports: a read syncs the sound CPU, so peek does not read them */
    if (off == 0x4016) return (uint8_t)(S.joyshift1 >> 15 & 1);
    if (off == 0x4017) return (uint8_t)((S.joyshift2 >> 15 & 1) | 0x1C);
    if (off == 0x4210) return (uint8_t)((S.nmiflag << 7) | 0x02);      /* the flag stays set */
    if (off == 0x4211) return (uint8_t)(S.timeup << 7);
    if (off >= 0x4200 && off < 0x4380) return cpu_reg_read((uint16_t)off);
    return 0;
}

/* One byte written as the CPU would write it (a register write has its effect), with no clock. A write to the ROM does nothing. */
void snes_poke8(uint32_t a, uint8_t v)
{
    if (!S.rom) return;
    raw_write(a & 0xFFFFFF, v);
}

/* The registers of the S-CPU, and the position in master clocks since the start of the machine. */
void snes_dbg_regs(snes_dbg_regs_t *r)
{
    cpu_regs_t c;
    cpu_get(&c);
    r->a = c.a; r->x = c.x; r->y = c.y; r->s = c.s; r->d = c.d; r->pc = c.pc; r->p = c.p; r->e = c.e; r->pb = c.pb; r->db = c.db;
    r->frames = S.frames;
    r->cycle = (uint64_t)S.frames * 262u * LINE_CLK + (uint64_t)(rs_line >= 0 ? (unsigned)S.line * LINE_CLK : 0) + (uint64_t)(snes_clk > 0 ? snes_clk : 0);
    r->waiting = cpu_waiting; r->stopped = cpu_stopped;
}

/* One instruction (an interrupt that is pending is taken first). The line and the frame do not advance: the clock counts on; a frame that follows ends the line. */
void snes_dbg_step(void)
{
    if (!S.rom) return;
    cpu_run_dbg(0x7FFFFFFF, 1);
}

/* Breakpoints: addr24 adds one (up to CPU_BP_MAX); -1 clears all. Returns how many are armed, or -1 when the table is full. */
int snes_dbg_break(int32_t addr)
{
    if (addr < 0) { cpu_nbp = 0; cpu_dbg_clear_stop(); return 0; }
    for (int i = 0; i < cpu_nbp; i++) if (cpu_bp[i] == (uint32_t)(addr & 0xFFFFFF)) return cpu_nbp;
    if (cpu_nbp >= CPU_BP_MAX) return -1;
    cpu_bp[cpu_nbp++] = (uint32_t)addr & 0xFFFFFF;
    return cpu_nbp;
}
