/* The tests of the C core of bm SNES (core/src/bm/snes_*.c): the 65C816 on small programs, the bus, and the SPC700
 * with its boot protocol. Run: make test-snes. */
#include "snes_int.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails, count;
#define CHECK(name, cond) do { count++; if (!(cond)) { fails++; printf("FAIL %s\n", name); } } while (0)

static cpu_regs_t R;
static void prog(const uint8_t *code, size_t n)
{
    static uint8_t rom[0x8000];
    memset(rom, 0, sizeof rom);
    memcpy(rom, code, n);
    rom[0x7FFC] = 0x00; rom[0x7FFD] = 0x80;
    snes_load(rom, sizeof rom, NULL);
    for (int i = 0; i < 10000 && !cpu_stopped; i++) cpu_step();
    cpu_get(&R);
}
#define PROG(...) do { static const uint8_t c_[] = { __VA_ARGS__ }; prog(c_, sizeof c_); } while (0)
#define FC (R.p & 1)
#define FZ ((R.p >> 1) & 1)
#define FN ((R.p >> 7) & 1)
#define FV ((R.p >> 6) & 1)
#define FX ((R.p >> 4) & 1)

static void cpu_tests(void)
{
    PROG(0x18,0xFB, 0xC2,0x30, 0xA9,0x34,0x12, 0x18, 0x69,0x01,0x00, 0xDB);
    CHECK("adc16", R.a == 0x1235 && !FC && !FZ && !FN && !R.e);
    PROG(0x18, 0xA9,0xFF, 0x69,0x01, 0xDB);
    CHECK("adc8 carry", (R.a & 0xFF) == 0 && FC && FZ);
    PROG(0x18, 0xA9,0x50, 0x69,0x50, 0xDB);
    CHECK("adc ov", (R.a & 0xFF) == 0xA0 && FV && FN && !FC);
    PROG(0x38, 0xA9,0x50, 0xE9,0xF0, 0xDB);
    CHECK("sbc", (R.a & 0xFF) == 0x60 && !FC && !FV);
    PROG(0xF8, 0x18, 0xA9,0x19, 0x69,0x28, 0xDB);
    CHECK("bcd add", (R.a & 0xFF) == 0x47 && !FC);
    PROG(0xF8, 0x18, 0xA9,0x99, 0x69,0x01, 0xDB);
    CHECK("bcd carry", (R.a & 0xFF) == 0x00 && FC);
    PROG(0xF8, 0x38, 0xA9,0x47, 0xE9,0x28, 0xDB);
    CHECK("bcd sub", (R.a & 0xFF) == 0x19 && FC);
    /* the 65C816 against the ares emulator and Snes9x (tests/snes/ref_diff.cpp): the cases that the old core got wrong */
    PROG(0xF8, 0x18, 0xA9,0xE1, 0x69,0xEB, 0xDB);
    CHECK("bcd odd digits", (R.a & 0xFF) == 0x32 && FC && !FV && !FN);          /* V comes from the sum before the top digit is corrected */
    PROG(0xF8, 0x38, 0xA9,0x00, 0xE9,0x01, 0xDB);
    CHECK("bcd sub borrow", (R.a & 0xFF) == 0x99 && !FC && FN);
    PROG(0xA9,0x5A, 0x85,0x01, 0xA2,0x02, 0xA9,0x00, 0xB5,0xFF, 0xDB);
    CHECK("emulation dp,X wraps in the page (D low = 0)", (R.a & 0xFF) == 0x5A);
    PROG(0xA9,0x12, 0xEB, 0xA9,0x34, 0x5B, 0xA2,0x00, 0x9A, 0x0B, 0xDB);
    CHECK("PHD in emulation mode does not wrap the stack", R.s == 0x01FE && snes_read(0x00FF) == 0x34 && snes_read(0x0100) == 0x12);
    PROG(0x18,0xFB, 0xC2,0x10, 0xA2,0x05,0x00, 0xCA, 0xD0,0xFD, 0xDB);
    CHECK("dex loop", R.x == 0 && FZ);
    PROG(0x20,0x08,0x80, 0xA9,0x11, 0xDB, 0xEA, 0xEA, 0xA9,0x22, 0x60);
    CHECK("jsr rts", (R.a & 0xFF) == 0x11 && R.s == 0x1FF);
    PROG(0xA9,0x12, 0x48, 0xA9,0x00, 0x68, 0xAA, 0xEB, 0xDB);
    CHECK("pha pla", R.x == 0x12 && (R.a & 0xFF) == 0x00 && ((R.a >> 8) & 0xFF) == 0x12);
    PROG(0xA9,0x77, 0x85,0x10, 0xA2,0x02, 0xA9,0x55, 0x95,0x10, 0xA9,0x20, 0x85,0x20, 0xA9,0x00, 0x85,0x21,
         0xA0,0x01, 0xB1,0x20, 0xDB);
    CHECK("wram", S.wram[0x10] == 0x77 && S.wram[0x12] == 0x55);
    CHECK("(dp),y", (R.a & 0xFF) == 0x00);
    PROG(0xA9,0x5A, 0x8F,0x34,0x12,0x7E, 0xA9,0x00, 0xAF,0x34,0x12,0x7E, 0x8F,0x01,0x00,0x7F, 0xDB);
    CHECK("long", S.wram[0x1234] == 0x5A && S.wram[0x10001] == 0x5A && (R.a & 0xFF) == 0x5A);
    PROG(0x18,0xFB, 0xC2,0x30, 0xA9,0x01,0x02, 0x8D,0x00,0x01, 0xA9,0x03,0x04, 0x8D,0x02,0x01,
         0xA2,0x00,0x01, 0xA0,0x00,0x02, 0xA9,0x03,0x00, 0x54,0x7E,0x7E, 0xDB);
    CHECK("mvn", S.wram[0x200] == 1 && S.wram[0x201] == 2 && S.wram[0x202] == 3 && S.wram[0x203] == 4 && R.a == 0xFFFF);
    PROG(0x18, 0xA9,0x81, 0x0A, 0x6A, 0xDB);
    CHECK("asl ror", (R.a & 0xFF) == 0x81 && !FC && FN);
    PROG(0xA9,0x10, 0xC9,0x10, 0xF0,0x02, 0xA9,0xFF, 0xDB);
    CHECK("cmp beq", (R.a & 0xFF) == 0x10 && FC && FZ);
    PROG(0x18,0xFB, 0xC2,0x10, 0xA2,0x34,0x12, 0xE2,0x10, 0xDB);
    CHECK("sep x", R.x == 0x34 && FX);
    PROG(0xA9,0x0F, 0x85,0x30, 0xA9,0xF0, 0x04,0x30, 0xDB);
    CHECK("tsb", S.wram[0x30] == 0xFF && FZ);
    PROG(0x22,0x10,0x80,0x00, 0xA9,0x33, 0xDB, 0xEA,0xEA,0xEA,0xEA,0xEA,0xEA,0xEA,0xEA,0xEA, 0xA9,0x44, 0x6B);
    CHECK("jsl rtl", (R.a & 0xFF) == 0x33);
    PROG(0xA9,0x07, 0x8D,0x02,0x42, 0xA9,0x09, 0x8D,0x03,0x42, 0xAD,0x16,0x42, 0xDB);
    CHECK("mul", (R.a & 0xFF) == 63);
    PROG(0xA9,0xE8, 0x8D,0x04,0x42, 0xA9,0x03, 0x8D,0x05,0x42, 0xA9,0x07, 0x8D,0x06,0x42, 0xAD,0x14,0x42, 0xDB);
    CHECK("div", (R.a & 0xFF) == 142);
    /* DMA: copy 4 bytes of WRAM to VRAM through $2118/$2119 (mode 1) */
    PROG(0x18,0xFB, 0xE2,0x20, 0xA9,0x11, 0x85,0x00, 0xA9,0x22, 0x85,0x01, 0xA9,0x33, 0x85,0x02, 0xA9,0x44, 0x85,0x03,
         0xA9,0x80, 0x8D,0x15,0x21,                         /* VMAIN: step 1 after the high byte */
         0xA9,0x01, 0x8D,0x00,0x43, 0xA9,0x18, 0x8D,0x01,0x43,
         0xA9,0x00, 0x8D,0x02,0x43, 0x8D,0x03,0x43, 0x8D,0x04,0x43,
         0xA9,0x04, 0x8D,0x05,0x43, 0xA9,0x00, 0x8D,0x06,0x43,
         0x8D,0x16,0x21, 0x8D,0x17,0x21,
         0xA9,0x01, 0x8D,0x0B,0x42, 0xDB);
    CHECK("dma to vram", S.vram[0] == 0x11 && S.vram[1] == 0x22 && S.vram[2] == 0x33 && S.vram[3] == 0x44);
    /* VRAM read buffer (Doom's stack trick): VMADD loads the buffer; a read that steps the address refills the buffer from the address BEFORE the step.
     * So a dummy pair after VMADD returns W0 and leaves W0 in the buffer, and the pairs after it give W0, W1, W2. */
    {
        snes_load((const uint8_t[0x8000]){ 0 }, 0x8000, NULL);
        snes_write(0x2115, 0x80);
        snes_write(0x2116, 0x00); snes_write(0x2117, 0x75);
        for (int i = 0; i < 4; i++) { snes_write(0x2118, (uint8_t)(0x10 + i)); snes_write(0x2119, (uint8_t)(0x20 + i)); }
        snes_write(0x2116, 0x00); snes_write(0x2117, 0x75);
        unsigned w[4];
        for (int i = 0; i < 4; i++) { w[i] = snes_read(0x2139); w[i] |= (unsigned)snes_read(0x213A) << 8; }   /* the first pair is the dummy read */
        CHECK("vram read dummy", w[0] == 0x2010);
        CHECK("vram read W0", w[1] == 0x2010);
        CHECK("vram read W1", w[2] == 0x2111);
        CHECK("vram read W2", w[3] == 0x2212);
        snes_write(0x2115, 0x00);                                /* step after the low byte */
        snes_write(0x2116, 0x00); snes_write(0x2117, 0x75);
        unsigned b0 = snes_read(0x2139), b1 = snes_read(0x2139), b2 = snes_read(0x2139);
        CHECK("vram read lo step", b0 == 0x10 && b1 == 0x10 && b2 == 0x11);
    }
}

/* the SPC700 through the ports, as a game does it */
static void upload(uint16_t addr, const uint8_t *b, int n)
{
    snes_load((const uint8_t[0x8000]){ 0 }, 0x8000, NULL);   /* a reset of every part */
    spc_reset();
    CHECK("greeting", spc_port_read(0) == 0xAA && spc_port_read(1) == 0xBB);
    spc_port_write(2, (uint8_t)addr); spc_port_write(3, (uint8_t)(addr >> 8));
    spc_port_write(1, 1); spc_port_write(0, 0xCC);
    CHECK("kick echo", spc_port_read(0) == 0xCC);
    for (int i = 0; i < n; i++) {
        spc_port_write(1, b[i]); spc_port_write(0, (uint8_t)i);
        CHECK("byte echo", spc_port_read(0) == (uint8_t)i);
    }
    spc_port_write(2, (uint8_t)addr); spc_port_write(3, (uint8_t)(addr >> 8));
    spc_port_write(1, 0); spc_port_write(0, (uint8_t)(n + 1));
    CHECK("jump echo", spc_port_read(0) == (uint8_t)(n + 1));   /* the game waits for it before it goes on */
}

extern uint8_t *spc_ram_ptr(void);

static void spc_tests(void)
{
    static const uint8_t p1[] = { 0xE8,0x07, 0x8D,0x06, 0xCF, 0xC4,0xF4, 0x8D,0x00, 0xE8,0x64, 0xCD,0x07, 0x9E,
                                  0xC4,0xF5, 0xCB,0xF6, 0x2F,0xFE };
    upload(0x200, p1, sizeof p1);
    spc_run(1000);
    CHECK("mul", spc_port_read(0) == 0x2A);
    CHECK("div A", spc_port_read(1) == 14);
    CHECK("div Y", spc_port_read(2) == 2);
    static const uint8_t p2[] = { 0xE8,0x42, 0xC4,0xF4, 0xE4,0xF5, 0xF0,0xFC, 0x60, 0x88,0x01, 0xC4,0xF6, 0x2F,0xFE };
    upload(0x300, p2, sizeof p2);
    spc_run(500);
    CHECK("hello", spc_port_read(0) == 0x42);
    spc_port_write(1, 5);
    spc_run(500);
    CHECK("answer", spc_port_read(2) == 6);
    static const uint8_t p3[] = { 0x8F,0x01,0xFA, 0x8F,0x01,0xF1, 0xE4,0xFD, 0xF0,0xFC, 0xC4,0xF7, 0x2F,0xFE };
    upload(0x400, p3, sizeof p3);
    for (int i = 0; i < 20; i++) spc_run(200);
    CHECK("timer", spc_port_read(3) != 0);
    static const uint8_t p4[] = { 0x8F,0x80,0xF1, 0x5F,0xC0,0xFF };
    upload(0x500, p4, sizeof p4);
    spc_run(200);
    CHECK("boot ROM again", spc_port_read(0) == 0xAA && spc_port_read(1) == 0xBB);
    /* Re-entry upload: rewriting a stale index (ipl_expect - 1) is ignored, and a jump followed immediately by a port 1 write starts execution. */
    spc_port_write(2, 0x00); spc_port_write(3, 0x06);
    spc_port_write(1, 1); spc_port_write(0, 0xCC);
    CHECK("re-entry kick echo", spc_port_read(0) == 0xCC);
    spc_port_write(1, 0x2F); spc_port_write(0, 0);
    CHECK("re-entry byte 0 echo", spc_port_read(0) == 0);
    spc_port_write(1, 0xFE); spc_port_write(0, 1);
    CHECK("re-entry byte 1 echo", spc_port_read(0) == 1);
    spc_port_write(1, 0x99); spc_port_write(0, 1);
    CHECK("stale index ignored echo", spc_port_read(0) == 1);
    CHECK("stale index keeps RAM", spc_ram_ptr()[0x601] == 0xFE);
    spc_port_write(2, 0x00); spc_port_write(3, 0x06);
    spc_port_write(1, 0); spc_port_write(0, 3);
    spc_port_write(1, 0x55);
    int run = 0, halt = 0; uint16_t pc = 0;
    spc_info(&run, &halt, &pc);
    CHECK("jump followed by port 1 write starts running", run == 1 && pc == 0x0600);
    CHECK("jump echo kept after port 1 write", spc_port_read(0) == 3);
}

/* the DSP: a looping square-wave sample plays on voice 0 and comes out of the ring as sound that changes sign */
static void dsp_tests(void)
{
    static const uint8_t prog[] = {
        0x8F,0x5D,0xF2, 0x8F,0x02,0xF3,                 /* DIR = $02 (the directory at $0200) */
        0x8F,0x04,0xF2, 0x8F,0x00,0xF3,                 /* voice 0: SRCN 0 */
        0x8F,0x05,0xF2, 0x8F,0x00,0xF3,                 /* ADSR1 0: GAIN is used */
        0x8F,0x07,0xF2, 0x8F,0x7F,0xF3,                 /* GAIN: direct, full */
        0x8F,0x00,0xF2, 0x8F,0x7F,0xF3,                 /* VOL L */
        0x8F,0x01,0xF2, 0x8F,0x7F,0xF3,                 /* VOL R */
        0x8F,0x02,0xF2, 0x8F,0x00,0xF3,                 /* PITCH low */
        0x8F,0x03,0xF2, 0x8F,0x10,0xF3,                 /* PITCH high: $1000, one sample a step */
        0x8F,0x0C,0xF2, 0x8F,0x7F,0xF3,                 /* master volume L */
        0x8F,0x1C,0xF2, 0x8F,0x7F,0xF3,                 /* master volume R */
        0x8F,0x6C,0xF2, 0x8F,0x00,0xF3,                 /* FLG: not muted */
        0x8F,0x4C,0xF2, 0x8F,0x01,0xF3,                 /* KON voice 0 */
        0x2F,0xFE,
    };
    upload(0x400, prog, sizeof prog);
    uint8_t *ram = spc_ram_ptr();
    ram[0x200] = 0x00; ram[0x201] = 0x03; ram[0x202] = 0x00; ram[0x203] = 0x03;    /* start and loop: $0300 */
    ram[0x300] = 0xC3;                                                              /* range 12, no filter, loop and end */
    for (int i = 0; i < 4; i++) { ram[0x301 + i] = 0x77; ram[0x305 + i] = 0x88; }  /* 8 samples of +7, 8 of -8 */
    for (int i = 0; i < 200; i++) spc_run(65);
    float out[2 * 128];
    memset(out, 0, sizeof out);
    snes_audio_mix(out, 128, 1.0f);
    float hi = 0, lo = 0;
    for (int i = 0; i < 128; i++) { if (out[2 * i] > hi) hi = out[2 * i]; if (out[2 * i] < lo) lo = out[2 * i]; }
    CHECK("dsp makes sound", hi > 0.05f && lo < -0.05f);
    CHECK("dsp left and right", out[100] == out[101]);
}

/* The scroll registers take two writes through one latch: the low byte first, then the high byte. The value must be what the game wrote, for
 * every low byte: the second write takes bits 0 to 2 of the first from the first value (a mask to 10 bits too early lost bit 2). */
static void scroll_tests(void)
{
    int bad = 0;
    for (int lo = 0; lo < 256; lo++)
        for (int hi = 0; hi < 4; hi++) {
            snes_ppu_write(0x210D, (uint8_t)lo); snes_ppu_write(0x210D, (uint8_t)hi);
            if ((S.hofs[0] & 0x3FF) != (hi << 8 | lo)) bad++;
            snes_ppu_write(0x2110, (uint8_t)lo); snes_ppu_write(0x2110, (uint8_t)hi);
            if ((S.vofs[1] & 0x3FF) != (hi << 8 | lo)) bad++;
        }
    CHECK("scroll registers: all 1024 values", bad == 0);
}

/* C1: the time of a frame in its parts. A fake clock that follows the emulated time (a master clock is a quarter of a microsecond): the CPU part is nearly all of the frame, and one frame in 8 is timed. */
extern int snes_clk;
static uint32_t fake_clock(void) { return (uint32_t)(((S.frames * 262 + S.line) * 1364 + snes_clk) / 4); }   /* the emulated time: a read costs nothing */
static uint32_t tick_clock(void) { static uint32_t t; return t += 3; }     /* a clock that only costs 3 microseconds a read: the cost of the reads must come off */
static void timing_tests(void)
{
    static const uint8_t loop[] = { 0x80, 0xFE };           /* BRA -2: the CPU spins */
    prog(loop, sizeof loop);
    snes_set_clock(fake_clock);
    for (int i = 0; i < 24; i++) snes_frame(0, 0, 1);
    snes_debug_t d;
    snes_debug(&d);
    snes_set_clock(NULL);
    CHECK("timing: instructions a frame", d.instr > 5000);
    CHECK("timing: cpu time a frame", d.us_cpu > 200);
    CHECK("timing: no DMA, no HDMA", d.us_dma == 0 && d.us_hdma == 0);
    CHECK("timing: the parts fit in the frame", d.us_cpu + d.us_ppu + d.us_spc <= d.us_frame + 2);
    /* the parts of the PPU: averages of a drawn frame, with the reads taken off (a clock that does nothing but cost reads gives no time to any part) */
    snes_set_clock(tick_clock);
    for (int i = 0; i < 24; i++) snes_frame(0, 0, 1);
    snes_debug(&d);
    snes_set_clock(NULL);
    CHECK("timing: the parts of the PPU are drawn-frame averages without the cost of the reads",
          d.us_bg < 40 && d.us_obj < 40 && d.us_win < 40 && d.us_comp < 40 && d.us_mix < 40);
    snes_debug(&d);
    CHECK("timing: a second read gives the same parts (no reset by the read)", d.us_bg < 40);
}

/* The V counter. The first picture line is V 1 (V 0 is the line before it); the NMI is at V 225. A V-IRQ at VTIME fires on the line whose V counter is VTIME, so VTIME 219 comes
 * 6 lines before the NMI. The handler reads the V counter ($2137 latch, $213D) and counts. (Super Mario Kart starts its IRQ routines 6 lines before the NMI; with 5 lines the
 * NMI came in the middle of a DMA set-up and the game wiped the video RAM.) */
static void vcounter_tests(void)
{
    static const uint8_t main_code[] = {
        0xA9, 0x00, 0x8D, 0x09, 0x42,                   /* LDA #VTIME (patched); STA $4209 */
        0xA9, 0x00, 0x8D, 0x0A, 0x42,                   /* LDA #VTIME high; STA $420A */
        0xA9, 0xA0, 0x8D, 0x00, 0x42,                   /* LDA #$A0; STA $4200: NMI and V-IRQ */
        0x58, 0x80, 0xFE                                /* CLI; BRA * */
    };
    static const uint8_t irq_code[] = {
        0xAD, 0x11, 0x42,                               /* LDA $4211 (acknowledge) */
        0xAD, 0x3F, 0x21, 0xAD, 0x37, 0x21,             /* LDA $213F (reset the read flip-flops); LDA $2137 (latch the counters) */
        0xAD, 0x3D, 0x21, 0x85, 0x00,                   /* LDA $213D; STA $00: V low */
        0xAD, 0x3D, 0x21, 0x85, 0x01,                   /* LDA $213D; STA $01: V high */
        0xE6, 0x02, 0x40                                /* INC $02; RTI */
    };
    static const uint8_t nmi_code[] = {
        0xAD, 0x10, 0x42,                               /* LDA $4210 (acknowledge) */
        0xAD, 0x3F, 0x21, 0xAD, 0x37, 0x21,             /* the same latch */
        0xAD, 0x3D, 0x21, 0x85, 0x03,                   /* STA $03: V low */
        0xAD, 0x3D, 0x21, 0x85, 0x04, 0x40              /* STA $04: V high; RTI */
    };
    static const int vt[] = { 1, 100, 219, 225, 261, 0 };
    for (unsigned i = 0; i < sizeof vt / sizeof vt[0]; i++) {
        static uint8_t rom[0x8000];
        memset(rom, 0, sizeof rom);
        memcpy(rom, main_code, sizeof main_code); rom[1] = (uint8_t)vt[i]; rom[6] = (uint8_t)(vt[i] >> 8);
        memcpy(rom + 0x100, irq_code, sizeof irq_code);
        memcpy(rom + 0x200, nmi_code, sizeof nmi_code);
        rom[0x7FFA] = 0x00; rom[0x7FFB] = 0x82;
        rom[0x7FFC] = 0x00; rom[0x7FFD] = 0x80; rom[0x7FFE] = 0x00; rom[0x7FFF] = 0x81;
        snes_load(rom, sizeof rom, NULL);
        for (int f = 0; f < 3; f++) snes_frame(0, 0, 0);
        char nm[64];
        snprintf(nm, sizeof nm, "V-IRQ at VTIME %d: the handler reads V = %d", vt[i], vt[i]);
        CHECK(nm, S.wram[0] + 256 * S.wram[1] == vt[i]);
        if (S.wram[0] + 256 * S.wram[1] != vt[i]) printf("  got %d (wram %02X %02X %02X)\n", S.wram[0] + 256 * S.wram[1], S.wram[0], S.wram[1], S.wram[2]);
        snprintf(nm, sizeof nm, "NMI: the V counter is 225 (VTIME %d)", vt[i]);
        CHECK(nm, S.wram[3] + 256 * S.wram[4] == 225);
        snprintf(nm, sizeof nm, "V-IRQ at VTIME %d: once a frame", vt[i]);
        CHECK(nm, S.wram[2] >= 2 && S.wram[2] <= 3);
    }
}

/* The handler of an H-IRQ writes HTIME while the line goes on, and the new time is still ahead of the clock: the comparator fires again in the same line
 * (Doom: HTIME $60, then $F8, then WAI; the core missed the second IRQ and the screen flickered). Each frame holds two IRQs: at H $10 and at H $C0. */
static void htime_rewrite_tests(void)
{
    static const uint8_t main_code[] = {
        0xA9, 0x64, 0x8D, 0x09, 0x42, 0xA9, 0x00, 0x8D, 0x0A, 0x42,   /* VTIME = 100 */
        0xA9, 0x10, 0x8D, 0x07, 0x42, 0xA9, 0x00, 0x8D, 0x08, 0x42,   /* HTIME = $10 */
        0xA9, 0x30, 0x8D, 0x00, 0x42,                                  /* V and H IRQ, no NMI */
        0x58, 0x80, 0xFE                                               /* CLI; BRA * */
    };
    static const uint8_t irq_code[] = {
        0xAD, 0x11, 0x42, 0xE6, 0x02, 0xA5, 0x02, 0x29, 0x01,         /* acknowledge; INC $02; LDA $02; AND #1 */
        0xF0, 0x06, 0xA9, 0xC0, 0x8D, 0x07, 0x42, 0x40,               /* odd: HTIME = $C0; RTI */
        0xA9, 0x10, 0x8D, 0x07, 0x42, 0x40                            /* even: HTIME = $10; RTI */
    };
    static uint8_t rom[0x8000];
    memset(rom, 0, sizeof rom);
    memcpy(rom, main_code, sizeof main_code);
    memcpy(rom + 0x100, irq_code, sizeof irq_code);
    rom[0x7FFC] = 0x00; rom[0x7FFD] = 0x80; rom[0x7FFE] = 0x00; rom[0x7FFF] = 0x81;
    snes_load(rom, sizeof rom, NULL);
    for (int f = 0; f < 3; f++) snes_frame(0, 0, 0);
    CHECK("HTIME rewritten in the IRQ line: two IRQs a frame", S.wram[2] >= 5);
    if (S.wram[2] < 5) printf("  got %d IRQs in 3 frames\n", S.wram[2]);
}

/* A key set before frame N is seen by the ROM in frame N: the auto-read at the start of the V-blank copies the pad that snes_frame got, and the NMI handler reads it at once. */
static void pad_latency_tests(void)
{
    static const uint8_t main_code[] = { 0xA9, 0x81, 0x8D, 0x00, 0x42, 0x80, 0xFE };      /* NMI and auto-read on; BRA * */
    static const uint8_t nmi_code[] = { 0xAD, 0x18, 0x42, 0x85, 0x02, 0xAD, 0x19, 0x42, 0x85, 0x03, 0x40 };   /* $02 = $4218, $03 = $4219; RTI */
    static uint8_t rom[0x8000];
    memset(rom, 0, sizeof rom);
    memcpy(rom, main_code, sizeof main_code);
    memcpy(rom + 0x100, nmi_code, sizeof nmi_code);
    rom[0x7FFA] = 0x00; rom[0x7FFB] = 0x81; rom[0x7FFC] = 0x00; rom[0x7FFD] = 0x80;
    snes_load(rom, sizeof rom, NULL);
    for (int f = 0; f < 3; f++) snes_frame(0, 0, 0);
    snes_frame(0x0881, 0, 0);
    CHECK("pad set for a frame is read in the same frame", S.wram[2] == 0x81 && S.wram[3] == 0x08);
    snes_frame(0, 0, 0);
    CHECK("pad released is read in the next frame", S.wram[2] == 0 && S.wram[3] == 0);
}

/* The manual pad port after the auto-read: the shift register is empty (reads 1), as on the console. Doom reads $4016 after the auto-read and takes a 0 for "no pad"
 * (it moved only while B was held). A strobe loads the pad again, and a read while the strobe is high gives the B button. */
static void manual_pad_tests(void)
{
    static const uint8_t main_code[] = { 0xA9, 0x81, 0x8D, 0x00, 0x42, 0x80, 0xFE };
    static const uint8_t nmi_code[] = { 0xAD, 0x16, 0x40, 0x85, 0x02, 0x40 };          /* $02 = $4016 (no strobe); RTI */
    static uint8_t rom[0x8000];
    memset(rom, 0, sizeof rom);
    memcpy(rom, main_code, sizeof main_code);
    memcpy(rom + 0x100, nmi_code, sizeof nmi_code);
    rom[0x7FFA] = 0x00; rom[0x7FFB] = 0x81; rom[0x7FFC] = 0x00; rom[0x7FFD] = 0x80;
    snes_load(rom, sizeof rom, NULL);
    for (int f = 0; f < 3; f++) snes_frame(0x0800, 0, 0);
    CHECK("$4016 after the auto-read reads 1 with no B held", (S.wram[2] & 1) == 1);
    snes_write(0x4016, 1); snes_write(0x4016, 0);
    CHECK("a strobe loads the pad: first bit is B (up only: 0)", (snes_read(0x4016) & 1) == 0);
    for (int i = 0; i < 3; i++) snes_read(0x4016);
    CHECK("fifth bit is Up (1)", (snes_read(0x4016) & 1) == 1);
}

extern int snes_dsp_pop(int16_t out[2]);
/* The sound runs at the speed of the speakers: a frame of the game that takes 25 ms (800 samples at 32 kHz leave the ring) while the machine makes 533 a frame.
 * With an output that plays the ring, the ring still holds what the output needs; without one (the tests) a frame makes 533 samples. */
extern int snes_dsp_pop(int16_t out[2]);
static void audio_lead_tests(void)
{
    static uint8_t rom[0x8000];
    memset(rom, 0, sizeof rom);
    rom[0] = 0x80; rom[1] = 0xFE;
    rom[0x7FFC] = 0x00; rom[0x7FFD] = 0x80;
    snes_load(rom, sizeof rom, NULL);
    snes_frame(0, 0, 0);
    int n1 = 0; int16_t smp[2]; while (snes_dsp_pop(smp)) n1++;
    CHECK("no output: a frame makes one frame of samples (533)", n1 > 520 && n1 < 550);
    float out[2] = { 0, 0 };
    snes_audio_mix(out, 1, 1.0f);                       /* an output plays the ring from now on */
    int starved = 0;
    for (int f = 0; f < 60; f++) {
        snes_frame(0, 0, 0);
        int got = 0; for (; got < 800 && snes_dsp_pop(smp); got++) {}      /* the speakers take 800 samples in a slow frame */
        if (f >= 3 && got < 800) starved++;
    }
    CHECK("a slow frame (800 samples leave the ring): the ring does not run dry", starved == 0);
    if (starved) printf("  %d frames of 57 starved\n", starved);
}

/* A game that uploads the music to the sound CPU byte by byte (the IPL handshake on $2140 to $2143: Super Mario Kart at boot, Yoshi's Island between
 * scenes) while an output plays the ring and the game is slow. With the sound's lead each answer waited for the CPU's clock to pass the lead: the upload
 * of 256 bytes took hundreds of frames of black screen. It must end in a few frames. */
static void upload_lead_tests(void)
{
    /* the sound program at $0200: MOV A,$F4; MOV $F4,A; BRA (it echoes port 0, as a driver's transfer loop does) */
    static const uint8_t code[] = {
        0xA5, 0x01, 0xF0, 0xFC,                                 /* w0: LDA $01; BEQ w0 (the test starts the upload) */
        0xAD, 0x40, 0x21, 0xC9, 0xAA, 0xD0, 0xF9,               /* w1: LDA $2140; CMP #$AA; BNE w1 */
        0xA9, 0x00, 0x8D, 0x42, 0x21, 0xA9, 0x02, 0x8D, 0x43, 0x21,     /* destination $0200 */
        0xA9, 0x01, 0x8D, 0x41, 0x21, 0xA9, 0xCC, 0x8D, 0x40, 0x21,     /* data follows; $CC */
        0xCD, 0x40, 0x21, 0xD0, 0xFB,                           /* w2: CMP $2140; BNE w2 */
        0xA2, 0x00,                                             /* LDX #0 */
        0xBD, 0x00, 0x81, 0x8D, 0x41, 0x21, 0x8E, 0x40, 0x21,   /* l1: LDA $8100,X; STA $2141; STX $2140 */
        0xEC, 0x40, 0x21, 0xD0, 0xFB,                           /* w3: CPX $2140; BNE w3 */
        0xE8, 0xE0, 0x06, 0xD0, 0xED,                           /* INX; CPX #6; BNE l1 */
        0xA9, 0x00, 0x8D, 0x41, 0x21,                           /* $2141 = 0: run */
        0xE8, 0xE8, 0x8E, 0x40, 0x21,                           /* INX; INX; STX $2140: start $0200 */
        0xA2, 0x01,                                             /* LDX #1 */
        0x8E, 0x40, 0x21,                                       /* l2: STX $2140 */
        0xEC, 0x40, 0x21, 0xD0, 0xFB,                           /* w4: CPX $2140; BNE w4 (the driver's echo) */
        0xE8, 0xD0, 0xF5,                                       /* INX; BNE l2 */
        0xA9, 0x01, 0x85, 0x00, 0x80, 0xFE                      /* $00 = 1; stop */
    };
    static const uint8_t spc_prog[] = { 0xE4, 0xF4, 0xC4, 0xF4, 0x2F, 0xFA };
    static uint8_t rom[0x8000];
    memset(rom, 0, sizeof rom);
    memcpy(rom, code, sizeof code);
    memcpy(rom + 0x100, spc_prog, sizeof spc_prog);
    rom[0x7FFC] = 0x00; rom[0x7FFD] = 0x80;
    snes_load(rom, sizeof rom, NULL);
    float out[2] = { 0, 0 };
    snes_audio_mix(out, 1, 1.0f);                       /* an output plays the ring: the lead is on */
    int16_t smp[2];
    for (int k = 0; k < 30; k++) {                      /* the game waits while the sound builds its lead */
        snes_frame(0, 0, 0);
        for (int got = 0; got < 800 && snes_dsp_pop(smp); got++) {}
    }
    S.wram[1] = 1;
    int f = 0;
    for (; f < 600 && S.wram[0] != 1; f++) {
        snes_frame(0, 0, 0);
        for (int got = 0; got < 800 && snes_dsp_pop(smp); got++) {}       /* a slow frame: the ring runs low */
    }
    CHECK("255 bytes to a running sound driver to the sound CPU ends in a few frames with the sound's lead on", S.wram[0] == 1 && f < 12);
    printf("  upload frames: %d\n", f);
}

static void upload_lead_write_seq_tests(void)
{
    /* Wait for $F4==1 and echo 1, then wait for $F4==2 and echo 2: tests that consecutive writes to $2140 in one frame are both seen. */
    static const uint8_t spc_prog[] = {
        0xE4,0xF4, 0x68,0x01, 0xD0,0xFA, 0xC4,0xF4,
        0xE4,0xF4, 0x68,0x02, 0xD0,0xFA, 0xC4,0xF4,
        0x2F,0xFE
    };
    static const uint8_t code[] = {
        0xAD,0x40,0x21, 0xC9,0xAA, 0xD0,0xF9,                   /* w1: LDA $2140; CMP #$AA; BNE w1 */
        0xA9,0x00, 0x8D,0x42,0x21, 0xA9,0x02, 0x8D,0x43,0x21,   /* $0200 */
        0xA9,0x01, 0x8D,0x41,0x21, 0xA9,0xCC, 0x8D,0x40,0x21,   /* kick $CC */
        0xCD,0x40,0x21, 0xD0,0xFB,
        0xA2,0x00,
        0xBD,0x00,0x81, 0x8D,0x41,0x21, 0x8E,0x40,0x21,
        0xEC,0x40,0x21, 0xD0,0xFB,
        0xE8, 0xE0,0x12, 0xD0,0xED,                             /* 18 bytes */
        0xA9,0x00, 0x8D,0x41,0x21, 0xE8, 0xE8, 0x8E,0x40,0x21,   /* jump to $0200 */
        0xEC,0x40,0x21, 0xD0,0xFB,
        0xA5,0x01, 0xF0,0xFC,                                   /* w0: LDA $01; BEQ w0 */
        0xA9,0x01, 0x8D,0x40,0x21,                             /* write #1 to $2140 */
        0xA2,0x1E, 0xCA, 0xD0,0xFD,                             /* ~150 CPU cycles */
        0xA9,0x02, 0x8D,0x40,0x21,                             /* write #2 to $2140 */
        0xAD,0x40,0x21, 0xC9,0x02, 0xD0,0xF9,                   /* poll $2140 == 2 */
        0xA9,0x01, 0x85,0x00, 0x80,0xFE                         /* $00 = 1; BRA * */
    };
    static uint8_t rom[0x8000];
    memset(rom, 0, sizeof rom);
    memcpy(rom, code, sizeof code);
    memcpy(rom + 0x100, spc_prog, sizeof spc_prog);
    rom[0x7FFC] = 0x00; rom[0x7FFD] = 0x80;
    snes_load(rom, sizeof rom, NULL);
    float out[2] = { 0, 0 };
    snes_audio_mix(out, 1, 1.0f);
    int16_t smp[2];
    for (int k = 0; k < 30; k++) {
        snes_frame(0, 0, 0);
        for (int got = 0; got < 800 && snes_dsp_pop(smp); got++) {}
    }
    S.wram[1] = 1;
    snes_frame(0, 0, 0);
    CHECK("consecutive $2140 writes in one frame with < 64 port accesses drop spc_lead", S.wram[0] == 1);
}

static void htime_edge_tests(void)
{
    static const uint8_t main_code[] = {
        0xA9, 0x53, 0x8D, 0x07, 0x42,   /* HTIME low = $53 (339) */
        0xA9, 0x01, 0x8D, 0x08, 0x42,   /* HTIME high = 1 */
        0xA9, 0x10, 0x8D, 0x00, 0x42,   /* H-IRQ enable */
        0x58,                           /* CLI */
        0xCB,                           /* WAI */
        0xEE, 0x00, 0x00,               /* INC $0000 */
        0xD0, 0xFA,                     /* BNE WAI */
        0xEE, 0x01, 0x00,               /* INC $0001 */
        0x80, 0xF5                      /* BRA WAI */
    };
    static const uint8_t irq_code[] = {
        0xAD, 0x11, 0x42,               /* LDA $4211 */
        0x40                            /* RTI */
    };
    static uint8_t rom[0x8000];
    memset(rom, 0, sizeof rom);
    memcpy(rom, main_code, sizeof main_code);
    memcpy(rom + 0x100, irq_code, sizeof irq_code);
    rom[0x7FFC] = 0x00; rom[0x7FFD] = 0x80;
    rom[0x7FFE] = 0x00; rom[0x7FFF] = 0x81;
    snes_load(rom, sizeof rom, NULL);
    for (int f = 0; f < 2; f++) snes_frame(0, 0, 0);
    int wakes = S.wram[0] + 256 * S.wram[1];
    CHECK("HTIME = 339 with WAI wakes CPU every scanline", wakes >= 520);
}

static void oamaddr_reload_tests(void)
{
    static uint8_t rom[0x8000];
    memset(rom, 0, sizeof rom);
    rom[0] = 0x80; rom[1] = 0xFE;
    rom[0x7FFC] = 0x00; rom[0x7FFD] = 0x80;
    snes_load(rom, sizeof rom, NULL);
    snes_write(0x2102, 0x10);
    snes_write(0x2103, 0x00);
    CHECK("oamaddr_reload set to 0x20", S.oamaddr_reload == 0x20 && S.oamaddr == 0x20);
    snes_write(0x2104, 0xAA);
    CHECK("oamaddr advances on $2104 write", S.oamaddr == 0x21);
    snes_write(0x2100, 0x0F);
    snes_frame(0, 0, 0);
    CHECK("oamaddr reloads at V-blank when inidisp = 0x0F", S.oamaddr == 0x20);
    snes_write(0x2104, 0xBB);
    CHECK("oamaddr advances on $2104 write before forced blank", S.oamaddr == 0x21);
    snes_write(0x2100, 0x80);
    snes_frame(0, 0, 0);
    CHECK("oamaddr does not reload at V-blank when inidisp = 0x80", S.oamaddr == 0x21);
}

int main(void)
{
    scroll_tests();
    timing_tests();
    vcounter_tests();
    htime_rewrite_tests();
    htime_edge_tests();
    pad_latency_tests();
    manual_pad_tests();
    audio_lead_tests();
    upload_lead_tests();
    upload_lead_write_seq_tests();
    oamaddr_reload_tests();
    cpu_tests();
    spc_tests();
    dsp_tests();
    printf("%d checks, %d failed\n", count, fails);
    return fails ? 1 : 0;
}
