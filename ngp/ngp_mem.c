/*
 * Memory map, I/O registers, timers, interrupts, micro DMA and the replacement
 * for the BIOS of the Neo Geo Pocket. See ngp.h for origin and license.
 */
#include "ngp_int.h"

ngp_t ngp;
uint8_t ngp_ram[0x8000] __attribute__((aligned(4)));
const uint8_t *ngp_rom;
uint32_t ngp_rom_size;
static uint8_t language = 1;

#include "ngp_font.h"

/* ======================================================================== */
/* Interrupts                                                               */
/* ======================================================================== */

/* Interrupt numbers are the positions in the table of user vectors that the
   BIOS keeps at 0x6FB8. */
enum {
    IRQ_SWI3, IRQ_SWI4, IRQ_SWI5, IRQ_SWI6, IRQ_ALARM, IRQ_VBLANK, IRQ_Z80,
    IRQ_T0, IRQ_T1, IRQ_T2, IRQ_T3, IRQ_TX, IRQ_RX, IRQ_RESERVED,
    IRQ_DMA0, IRQ_DMA1, IRQ_DMA2, IRQ_DMA3, IRQ_COUNT
};

/* Priority register - 0x70, bit 7 = upper half */
static const uint8_t irq_reg[IRQ_COUNT] = {
    0, 0, 0, 0, 0x00, 0x01, 0x81, 0x03, 0x83, 0x04, 0x84, 0x07, 0x87, 0,
    0x09, 0x89, 0x0A, 0x8A
};

static inline unsigned irq_level(unsigned n)
{
    unsigned v = ngp.io[0x70 + (irq_reg[n] & 15)];
    return (irq_reg[n] & 0x80 ? v >> 4 : v) & 7;
}

/* Ends the current slice after this instruction */
static inline void break_slice(void)
{
    if (ngp_cpu.icount > 0) {
        ngp.slice -= ngp_cpu.icount;
        ngp_cpu.icount = 0;
    }
}

void NGP_RAMFUNC(ngp_irq_poll)(void)
{
    if (ngp.irq_pending) {
        ngp.irq_check = 1;
        break_slice();
    }
}

static void NGP_RAMFUNC(irq_set)(unsigned irq)
{
    ngp.irq_pending |= 1u << irq;
    ngp.irq_check = 1;
    break_slice();
}

/* Between two instructions: takes the highest interrupt that is allowed */
static void NGP_RAMFUNC(irq_take)(void)
{
    cpu_t *c = &ngp_cpu;
    unsigned best = 0, blev = 0, n;
    uint32_t p = ngp.irq_pending >> IRQ_ALARM;
    uint32_t pc;

    ngp.irq_check = 0;
    for (n = IRQ_ALARM; p; n++, p >>= 1) {
        unsigned l;
        if (!(p & 1))
            continue;
        l = irq_level(n);
        if (l != 7 && l > blev) {
            blev = l;
            best = n;
        }
    }
    if (!blev || blev < ((c->sr >> 12) & 7))
        return;
    ngp.irq_pending &= ~(1u << best);
    pc = (uint32_t)((uintptr_t)c->pc - c->pcdelta);
    if (c->halted) {
        c->halted = 0;
        pc++;                       /* continue behind HALT */
    }
    c->r[R_XSP] -= 6;
    ngp_w32(c->r[R_XSP] + 2, pc);
    ngp_w16(c->r[R_XSP], c->sr);
    c->sr = (c->sr & 0x8FFF) | ((blev + 1) << 12);
    ngp_cpu_setpc(c, ngp_r32(0x6FB8 + best * 4));
    c->icount -= 36 << c->shift;
}

void ngp_soft_int(cpu_t *c, unsigned n)
{
    uint32_t pc = (uint32_t)((uintptr_t)c->pc - c->pcdelta);

    if (n == 1) {                   /* system call, number in RW3 */
        ngp_bios_call(((uint8_t *)&c->r[12])[1] & 0x1F);
        return;
    }
    if (n < 3 || n > 6) {
        NGPLOG("SWI %u at %06X\n", n, (unsigned)pc);
        return;
    }
    c->r[R_XSP] -= 6;
    ngp_w32(c->r[R_XSP] + 2, pc);
    ngp_w16(c->r[R_XSP], c->sr);
    ngp_cpu_setpc(c, ngp_r32(0x6FB8 + (n - 3) * 4));
}

/* ---- micro DMA ---------------------------------------------------------- */

static void NGP_RAMFUNC(dma_step)(unsigned ch)
{
    uint32_t *cr = ngp_cpu.cr;
    uint32_t *src = &cr[ch], *dst = &cr[4 + ch];
    uint16_t *count = (uint16_t *)&cr[8 + ch];      /* the upper half is the mode */
    unsigned mode = count[1] & 0x1F;
    unsigned size = mode & 3;
    int step = 1 << size;

    if ((mode >> 2) == 5) {
        (*src)++;
        ngp_cpu.icount -= 10 << ngp_cpu.shift;
    } else {
        switch (size) {
        case 0: ngp_w8(*dst, ngp_r8(*src)); break;
        case 1: ngp_w16(*dst, ngp_r16(*src)); break;
        case 2: ngp_w32(*dst, ngp_r32(*src)); break;
        }
        switch (mode >> 2) {
        case 0: *dst += step; break;
        case 1: *dst -= step; break;
        case 2: *src += step; break;
        case 3: *src -= step; break;
        }
        ngp_cpu.icount -= (size == 2 ? 20 : 16) << ngp_cpu.shift;
    }
    if (!--count[0]) {
        ngp.io[0x7C + ch] = 0;
        irq_set(IRQ_DMA0 + ch);
    }
}

/* A device wants an interrupt: micro DMA goes first */
void NGP_RAMFUNC(ngp_irq_raise)(unsigned irq, unsigned vec)
{
    unsigned ch;

    for (ch = 0; ch < 4; ch++)
        if (ngp.io[0x7C + ch] == vec) {
            dma_step(ch);
            return;
        }
    irq_set(irq);
}

/* ======================================================================== */
/* Timers                                                                   */
/* ======================================================================== */

/* The prescaler gives T1 every 128 clocks, T4 every 512, T16 every 2048 and
   T256 every 32768. */
static const uint8_t t02_shift[4] = { 0, 7, 9, 11 };
static const uint8_t t13_shift[4] = { 0, 7, 11, 15 };

#define TRUN    ngp.io[0x20]
#define TREG(n) ngp.io[(n) < 2 ? 0x22 + (n) : 0x24 + (n)]      /* 22 23 26 27 */
#define TMOD(p) ngp.io[(p) ? 0x28 : 0x24]
#define TFFCR   ngp.io[0x25]

static inline unsigned timer_shift(unsigned n)
{
    unsigned m = TMOD(n >> 1);
    return n & 1 ? t13_shift[(m >> 2) & 3] : t02_shift[m & 3];
}

static inline bool timer_16bit(unsigned pair)
{
    return (TMOD(pair) >> 6) == 1;
}

static inline unsigned timer_target(unsigned n)
{
    unsigned t = TREG(n);
    return t ? t : 256;
}

static void NGP_RAMFUNC(timer_match)(unsigned n);

/* Counts one timer up by some steps; the slices end on every match */
static void NGP_RAMFUNC(timer_count)(unsigned n, unsigned steps)
{
    unsigned left;

    if (!(TRUN & (1 << n)))
        return;
    if (timer_16bit(n >> 1)) {
        if (n & 1)
            return;
        while (steps) {
            unsigned target = TREG(n) | (TREG(n + 1) << 8);
            left = (uint16_t)(target - ngp.timer[n] - 1) + 1u;
            if (steps < left) {
                ngp.timer[n] += steps;
                return;
            }
            steps -= left;
            ngp.timer[n] = 0;
            timer_match(n + 1);
        }
        return;
    }
    while (steps) {
        left = (uint8_t)(TREG(n) - ngp.timer[n] - 1) + 1u;
        if (steps < left) {
            ngp.timer[n] = (uint8_t)(ngp.timer[n] + steps);
            return;
        }
        steps -= left;
        ngp.timer[n] = 0;
        timer_match(n);
    }
}

static void NGP_RAMFUNC(timer_match)(unsigned n)
{
    unsigned pair = n >> 1;
    unsigned ffsrc = (TFFCR >> (pair * 4)) & 3;     /* bit 0 = source, bit 1 = invert */

    if ((ffsrc & 2) && ((ffsrc & 1) == (n & 1) || timer_16bit(pair))) {
        if (pair) {
            ngp.ff3 ^= 1;
            if (ngp.ff3)
                ngp_z80_irq(1);
        } else
            ngp.ff1 ^= 1;
    }
    ngp_irq_raise(IRQ_T0 + n, 0x10 + n);
    if (!(n & 1) && !(TMOD(pair) & 0x0C))
        timer_count(n + 1, 1);
}

static void NGP_RAMFUNC(timers_advance)(uint32_t clocks)
{
    uint32_t from = ngp.prescaler, to;
    unsigned n;

    if (!(TRUN & 0x80))
        return;
    to = from + clocks;
    ngp.prescaler = to & 0xFFFFF;
    if (!(TRUN & 0x0F))
        return;
    for (n = 0; n < 4; n++) {
        unsigned s;
        if (!(TRUN & (1 << n)) || !(s = timer_shift(n)))
            continue;
        timer_count(n, (to >> s) - (from >> s));
    }
}

/* Clocks until the next match, at most max */
static int32_t NGP_RAMFUNC(timers_next)(int32_t max)
{
    unsigned n;

    if ((TRUN & 0x8F) <= 0x80)
        return max;
    for (n = 0; n < 4; n++) {
        unsigned s, steps;
        int32_t t;
        if (!(TRUN & (1 << n)) || !(s = timer_shift(n)))
            continue;
        if (timer_16bit(n >> 1)) {
            if (n & 1)
                continue;
            steps = (uint16_t)((TREG(n) | (TREG(n + 1) << 8)) - ngp.timer[n] - 1) + 1u;
        } else
            steps = (uint8_t)(TREG(n) - ngp.timer[n] - 1) + 1u;
        t = (int32_t)((steps << s) - (ngp.prescaler & ((1u << s) - 1)));
        if (t < max)
            max = t;
    }
    return max;
}

/* ======================================================================== */
/* Time                                                                     */
/* ======================================================================== */

/* Accounts for the clocks the CPU has used since the last call */
void NGP_RAMFUNC(ngp_sync)(void)
{
    int32_t used = ngp.slice - ngp_cpu.icount;

    if (used <= 0 || ngp.in_sync)
        return;
    ngp.in_sync = 1;
    ngp.slice = ngp_cpu.icount;
    ngp.line_left -= used;
    if (ngp.z80_on)
        ngp_z80_run(used);
    ngp.frame_clk += used;
    timers_advance(used);
    ngp.in_sync = 0;
}

static void NGP_RAMFUNC(run_line)(void)
{
    ngp.line_left += NGP_CLOCKS_PER_LINE;
    while (ngp.line_left > 0) {
        ngp.slice = timers_next(ngp.line_left);
        ngp_cpu.icount = ngp.slice;
        if (ngp.irq_check) {
            irq_take();
        }
        if (ngp_cpu.halted)
            ngp_cpu.icount = 0;
        else
            ngp_cpu_run();
        ngp_sync();
    }
}

void NGP_RAMFUNC(ngp_run_frame)(uint8_t input, bool draw)
{
    unsigned line;

    ngp.input = input & 0x7F;
    NGP_VID(0x6F82) = ngp.input;
    ngp.frame_clk = 0;
    ngp_snd_frame_start();
    for (line = 0; line < NGP_LINES; line++) {
        ngp.line = line;
        NGP_VID(0x8009) = line;
        run_line();
        /* The registers of the picture are taken over at the end of a line,
           before the handler of its H-blank interrupt changes them. */
        if (line < NGP_HEIGHT) {
            ngp_gfx_latch();
            if (draw)
                ngp_gfx_line(line);
        }
        if ((line < NGP_HEIGHT - 1 || line == NGP_LINES - 1) && (NGP_VID(0x8000) & 0x40)
            && !(TMOD(0) & 3))
            timer_count(0, 1);
        if (line == NGP_HEIGHT - 1) {
            NGP_VID(0x8010) |= 0x40;
            if (NGP_VID(0x8000) & 0x80)
                ngp_irq_raise(IRQ_VBLANK, 0x0B);
        }
    }
    NGP_VID(0x8010) = 0;
    ngp_snd_frame_end();
    ngp.frame_clk = 0;          /* ngp_audio() makes nothing more until the next frame */
}

/* ======================================================================== */
/* I/O registers, 0x00-0xFF                                                 */
/* ======================================================================== */

static uint32_t NGP_RAMFUNC(io_read)(uint32_t a)
{
    switch (a) {
    case 0x22: case 0x23: case 0x24: case 0x25:
    case 0x26: case 0x27: case 0x28:
        return 0x04;                        /* write only */
    case 0x71:
        return ((ngp.irq_pending >> IRQ_VBLANK) & 1) << 3 | ((ngp.irq_pending >> IRQ_Z80) & 1) << 7;
    case 0x73:
        return ((ngp.irq_pending >> IRQ_T0) & 1) << 3 | ((ngp.irq_pending >> IRQ_T1) & 1) << 7;
    case 0x74:
        return ((ngp.irq_pending >> IRQ_T2) & 1) << 3 | ((ngp.irq_pending >> IRQ_T3) & 1) << 7;
    case 0x77:
        return ((ngp.irq_pending >> IRQ_TX) & 1) << 3 | ((ngp.irq_pending >> IRQ_RX) & 1) << 7;
    case 0x70: case 0x72: case 0x75: case 0x76: case 0x78: case 0x79: case 0x7A:
        return 0;
    case 0x91: {                            /* reading the year latches the clock */
        uint8_t t[7];
        unsigned i;
        ngp_cpu.effect = 1;
        ngp_get_time(t);
        for (i = 0; i < 6; i++)
            ngp.io[0x91 + i] = ((t[i] / 10) << 4) | (t[i] % 10);
        ngp.io[0x97] = ((t[0] & 3) << 4) | (t[6] & 15);
        return ngp.io[0x91];
    }
    case 0xB0:
        return ngp.input;
    case 0xB1:
        return 0x07;                        /* power button up, clock battery present */
    case 0xBC:
        ngp_cpu.effect = 1;
        ngp_sync();
        return ngp.comm;
    }
    return ngp.io[a];
}

static void irq_ack(uint32_t a, unsigned d)
{
    unsigned n;

    for (n = IRQ_ALARM; n < IRQ_COUNT; n++)
        if (n != IRQ_RESERVED && (irq_reg[n] & 15) == a - 0x70 && !(d & (irq_reg[n] & 0x80 ? 0x80 : 0x08)))
            ngp.irq_pending &= ~(1u << n);
}

static void NGP_RAMFUNC(io_write)(uint32_t a, uint32_t d)
{
    d &= 0xFF;
    if (a >= 0x20 && a <= 0x29) {
        unsigned n;
        ngp_sync();
        ngp.io[a] = d;
        if (a == 0x20) {
            for (n = 0; n < 4; n++)
                if (!(d & (1 << n)))
                    ngp.timer[n] = 0;
            if (!(d & 0x80))
                ngp.prescaler = 0;
        } else if (a == 0x25) {
            /* bits 2-3 and 6-7: invert, set, clear or leave the flip-flop */
            for (n = 0; n < 2; n++) {
                uint8_t *ff = n ? &ngp.ff3 : &ngp.ff1;
                switch ((d >> (n * 4 + 2)) & 3) {
                case 0: *ff ^= 1; break;
                case 1: *ff = 1; break;
                case 2: *ff = 0; break;
                }
            }
        }
#ifdef NGP_TRACE
        if ((a == 0x24 || a == 0x28) && (d >> 6))
            NGPLOG("timer mode %02X=%02X\n", (unsigned)a, (unsigned)d);
#endif
        break_slice();
        return;
    }
    if (a >= 0x70 && a <= 0x7A) {
        irq_ack(a, d);
        ngp.io[a] = d;
        ngp_irq_poll();
        return;
    }
    switch (a) {
    case 0x80:
        NGPLOG("clock gear %u\n", (unsigned)(d & 7));
        ngp_sync();
        ngp.io[a] = d;
        ngp_cpu.shift = (d & 7) > 4 ? 4 : (d & 7);
        break_slice();
        return;
    case 0xA0:
        if (!ngp.z80_on) {
            ngp_sync();
            ngp_snd_sync(ngp.frame_clk);
            ngp_snd_right(d);
        }
        return;
    case 0xA1:
        if (!ngp.z80_on) {
            ngp_sync();
            ngp_snd_sync(ngp.frame_clk);
            ngp_snd_left(d);
        }
        return;
    case 0xA2: case 0xA3:
        ngp_sync();
        ngp_snd_sync(ngp.frame_clk);
        ngp.dac[a & 1] = d;
        return;
    case 0xB8:
        if (d == 0x55 || d == 0xAA) {
            ngp_sync();
            ngp_snd_sync(ngp.frame_clk);
            ngp.psg_on = d == 0x55;
        }
        break;
    case 0xB9:
        if (d == 0x55 || d == 0xAA) {
            ngp_sync();
            ngp.z80_on = d == 0x55;
            ngp.z80_clk = 0;
            ngp_z80_reset();
        }
        break;
    case 0xBA:
        ngp_sync();
        if (ngp.z80_on)
            ngp_z80_nmi();
        break;
    case 0xBC:
        ngp_sync();
        ngp.comm = d;
        return;
    }
    ngp.io[a] = d;
}

/* ======================================================================== */
/* Memory                                                                   */
/* ======================================================================== */

/* System calls. The addresses are those of the real BIOS. */
static const uint16_t bios_vec[0x1B] = {
    0x27A2, 0x1030, 0x1440, 0x12B4, 0x1222, 0x8D8A, 0x6FD8, 0x7042, 0x7082,
    0x149B, 0x1033, 0x1487, 0x731F, 0x70CA, 0x17C4, 0x1032, 0x2BBD, 0x2C0C,
    0x2C44, 0x2C86, 0x2CB4, 0x2D27, 0x2D33, 0x2D3A, 0x2D4E, 0x2D6C, 0x2D85
};

int ngp_bios_entry(uint32_t a)
{
    unsigned i;

    for (i = 0; i < 0x1B; i++)
        if (a == (0xFF0000u | bios_vec[i]))
            return i;
    return -1;
}

static uint32_t bios_r8(uint32_t a)
{
    a &= 0xFFFF;
    if (a >= 0xFE00 && a < 0xFE00 + 0x1B * 4)
        return (0xFF0000u | bios_vec[(a - 0xFE00) >> 2]) >> ((a & 3) * 8) & 0xFF;
    if (a >= 0x8DCF && a < 0x8DCF + 0x800)
        return ngp_font[a - 0x8DCF];
    return 0;
}

/* Code outside the first 2 MB of the cartridge */
const uint8_t *ngp_code(uint32_t a)
{
    static const uint8_t call[] = { 0x1F, 0x0E };       /* system call, RET */
    static const uint8_t reti[] = { 0x07, 0x07 };
    static const uint8_t stop[] = { 0x68, 0xFE, 0x68, 0xFE, 0x68, 0xFE, 0x68, 0xFE };

    if (a >= 0x4000 && a < 0xC000)
        return &ngp_ram[a - 0x4000];
    if (a >= 0x800000 && a - 0x600000 < ngp_rom_size)
        return ngp_rom + (a - 0x600000);
    if (a >= 0xFF0000) {
        if (a == 0xFF23DF)
            return reti;                                /* interrupt without a handler */
        if (ngp_bios_entry(a) >= 0)
            return call;
        if (ngp_bios_entry(a - 1) >= 0)
            return call + 1;                            /* back from an interrupt */
    }
    NGPLOG("jump to %06X\n", (unsigned)a);
    return stop;
}

/* 0x200000 and up */
static uint32_t NGP_RAMFUNC(far_r8)(uint32_t a)
{
    uint32_t off = a - 0x200000;

    if (a >= 0x400000) {
        if (a >= 0xFF0000)
            return bios_r8(a);
        if (a < 0x800000 || a >= 0xA00000)
            return 0;
        off = a - 0x600000;
    }
    if (ngp_flash_special)
        return ngp_flash_read(off);
    return off < ngp_rom_size ? ngp_rom[off] : 0;
}

uint32_t NGP_RAMFUNC(ngp_r8)(uint32_t a)
{
    uint32_t r;

    a &= 0xFFFFFF;
    r = a - 0x4000;
    if (r < 0x8000) {
        if (a == 0x8008) {                  /* horizontal position */
            ngp_cpu.effect = 1;
            return (uint8_t)((ngp.line_left - (ngp.slice - ngp_cpu.icount)) >> 2);
        }
        return ngp_ram[r];
    }
    if (a >= 0x200000)
        return far_r8(a);
    return a < 0x100 ? io_read(a) : 0;
}

uint32_t NGP_RAMFUNC(ngp_r16)(uint32_t a)
{
    uint32_t r;

    a &= 0xFFFFFF;
    r = a - 0x4000;
    if (r < 0x7FFF)
        return (a & 1) ? (uint32_t)(ngp_ram[r] | ngp_ram[r + 1] << 8)
                       : *(const uint16_t *)(const void *)&ngp_ram[r];
    r = a - 0x200000;
    if (r < 0x200000 && r + 1 < ngp_rom_size && !ngp_flash_special)
        return ngp_rom[r] | ngp_rom[r + 1] << 8;
    return ngp_r8(a) | ngp_r8(a + 1) << 8;
}

uint32_t NGP_RAMFUNC(ngp_r32)(uint32_t a)
{
    uint32_t r;

    a &= 0xFFFFFF;
    r = a - 0x4000;
    if (r < 0x7FFD) {
        const uint8_t *p = &ngp_ram[r];
        if (!(a & 3))
            return *(const uint32_t *)(const void *)p;
        if (!(a & 1))
            return ((const uint16_t *)(const void *)p)[0]
                | (uint32_t)((const uint16_t *)(const void *)p)[1] << 16;
        return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
    }
    r = a - 0x200000;
    if (r < 0x200000 && r + 3 < ngp_rom_size && !ngp_flash_special) {
        const uint8_t *p = &ngp_rom[r];
        return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
    }
    return ngp_r16(a) | ngp_r16(a + 2) << 16;
}

/* Everything that is not RAM */
static void NGP_RAMFUNC(far_w8)(uint32_t a, uint32_t d)
{
    if (a < 0x100) {
        io_write(a, d);
    } else if (a >= 0x8000 && a < 0x8800) {
        ngp_gfx_write(a, d);
    } else if (a >= 0x8800 && a < 0x8900) {
        ngp_ram[a - 0x4000] = d;
        ngp_spr_dirty = 1;
    } else if (a >= 0x200000 && a < 0x400000) {
        ngp_flash_write(a - 0x200000, d);
    } else if (a >= 0x800000 && a < 0xA00000) {
        ngp_flash_write(a - 0x600000, d);
    }
}

/* RAM and video memory without side effects: 0x4000-0x7FFF and 0x8900-0xBFFF */
static inline bool plain_ram(uint32_t a)
{
    return a - 0x4000 < 0x8000 && a - 0x8000 >= 0x900;
}

void NGP_RAMFUNC(ngp_w8)(uint32_t a, uint32_t d)
{
    ngp_cpu.effect = 1;
    a &= 0xFFFFFF;
    if (plain_ram(a))
        ngp_ram[a - 0x4000] = d;
    else
        far_w8(a, d);
}

void NGP_RAMFUNC(ngp_w16)(uint32_t a, uint32_t d)
{
    ngp_cpu.effect = 1;
    a &= 0xFFFFFF;
    if (plain_ram(a) && !(a & 1)) {
        *(uint16_t *)(void *)&ngp_ram[a - 0x4000] = d;
        return;
    }
    ngp_w8(a, d);
    ngp_w8(a + 1, d >> 8);
}

void NGP_RAMFUNC(ngp_w32)(uint32_t a, uint32_t d)
{
    ngp_cpu.effect = 1;
    a &= 0xFFFFFF;
    if (plain_ram(a) && plain_ram(a + 3)) {
        uint8_t *p = &ngp_ram[a - 0x4000];
        if (!(a & 3)) {
            *(uint32_t *)(void *)p = d;
        } else if (!(a & 1)) {
            ((uint16_t *)(void *)p)[0] = d;
            ((uint16_t *)(void *)p)[1] = d >> 16;
        } else {
            p[0] = d;
            p[1] = d >> 8;
            p[2] = d >> 16;
            p[3] = d >> 24;
        }
        return;
    }
    ngp_w16(a, d);
    ngp_w16(a + 2, d >> 16);
}

/* ======================================================================== */
/* System calls                                                             */
/* ======================================================================== */

/* Bank 3 carries the parameters */
#define RB(n)   (((uint8_t *)&ngp_cpu.r[12])[n])
#define RA3     RB(0)
#define RW3     RB(1)
#define RC3     RB(4)
#define RB3     RB(5)
#define RBC3    (*(uint16_t *)&ngp_cpu.r[13])
#define RWA3    (*(uint16_t *)&ngp_cpu.r[12])
#define XDE3    ngp_cpu.r[14]
#define XHL3    ngp_cpu.r[15]

static void sys_font(void)
{
    unsigned i, j;
    uint8_t *dst = &NGP_VID(0xA000);
    unsigned fg = RA3 & 3, bg = (RA3 >> 4) & 3;

    for (i = 0; i < 0x800; i++) {
        unsigned bits = ngp_font[i], v = 0;
        for (j = 0; j < 8; j++, bits <<= 1)
            v = (v << 2) | (bits & 0x80 ? fg : bg);
        *dst++ = v;
        *dst++ = v >> 8;
    }
}

static void int_level(unsigned num, unsigned level)
{
    static const uint8_t which[10] = {
        IRQ_ALARM, IRQ_Z80, IRQ_T0, IRQ_T1, IRQ_T2, IRQ_T3,
        IRQ_DMA0, IRQ_DMA1, IRQ_DMA2, IRQ_DMA3
    };
    unsigned r, v;

    if (num > 9)
        return;
    r = irq_reg[which[num]];
    v = ngp.io[0x70 + (r & 15)];
    if (r & 0x80)
        v = (v & 0x0F) | (level & 7) << 4;
    else
        v = (v & 0xF0) | (level & 7);
    io_write(0x70 + (r & 15), v);
}

void ngp_bios_call(unsigned n)
{
    unsigned i;

    switch (n) {
    case 0x00:                              /* VECT_SHUTDOWN */
        NGPLOG("shutdown\n");
        break;
    case 0x01:                              /* VECT_CLOCKGEARSET */
        NGPLOG("clock gear call %u %u\n", RB3, RC3);
        break;
    case 0x02:                              /* VECT_RTCGET */
        for (i = 0; i < 7; i++)
            ngp_w8(XHL3 + i, io_read(0x91 + i));
        break;
    case 0x04:                              /* VECT_INTLVSET */
        int_level(RC3, RB3);
        break;
    case 0x05:                              /* VECT_SYSFONTSET */
        sys_font();
        break;
    case 0x06: {                            /* VECT_FLASHWRITE */
        uint32_t len = (uint32_t)RBC3 * 256, src = XHL3;
        uint32_t dst = (XDE3 & 0x1FFFFF) + (RA3 == 1 ? 0x200000 : 0);
        while (len--)
            ngp_flash_program(dst++, ngp_r8(src++));
        RA3 = 0;
        break;
    }
    case 0x07:                              /* VECT_FLASHALLERS */
        ngp_flash_erase_chip(RA3 == 1);
        RA3 = 0;
        break;
    case 0x08:                              /* VECT_FLASHERS */
        ngp_flash_erase_block(RA3 == 1, RB3);
        RA3 = 0;
        break;
    case 0x09: case 0x0B:                   /* VECT_ALARMSET, VECT_ALARMDOWNSET */
    case 0x0D:                              /* VECT_FLASHPROTECT */
    case 0x10:                              /* VECT_COMINIT */
    case 0x13:                              /* VECT_COMCREATEDATA */
        RA3 = 0;
        break;
    case 0x0E:                              /* VECT_GEMODESET */
        break;
    case 0x14:                              /* VECT_COMGETDATA: nothing received */
        RA3 = 1;
        break;
    case 0x15:                              /* VECT_COMONRTS */
        ngp.io[0xB2] = 0;
        break;
    case 0x16:                              /* VECT_COMOFFRTS */
        ngp.io[0xB2] = 1;
        break;
    case 0x17: case 0x18:                   /* VECT_COMSENDSTATUS, VECT_COMRECEIVESTATUS */
        RWA3 = 0;
        break;
    case 0x19:                              /* VECT_COMCREATEBUFDATA */
        XHL3 += RB3;
        RB3 = 0;
        break;
    }
}

/* ======================================================================== */
/* Power on                                                                 */
/* ======================================================================== */

/* The I/O registers as the BIOS leaves them */
static const uint8_t io_start[0x80] = {
    0x00, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x08, 0xFF, 0xFF,
    0x34, 0x3C, 0xFF, 0xFF, 0xFF, 0x3F, 0x00, 0x00, 0x3F, 0xFF, 0x2D, 0x01, 0xFF, 0xFF, 0x03, 0xB2,
    0x80, 0x00, 0x01, 0x90, 0x03, 0xB0, 0x90, 0x62, 0x05, 0x00, 0x00, 0x00, 0x0C, 0x0C, 0x4C, 0x4C,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x30, 0x00, 0x00, 0x00, 0x20, 0xFF, 0x80, 0x7F,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x30, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x20, 0x69, 0x15, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0xFF, 0xFF,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x17, 0x17, 0x03, 0x03, 0x02, 0x00, 0x00, 0x4E,
    0x02, 0x32, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

void ngp_reset(void)
{
    /* Metal Slug 2nd Mission relies on these characters of the BIOS */
    static const uint8_t chars[64] = {
        255, 63, 255, 255, 0, 252, 255, 255, 255, 63, 3, 0, 255, 255, 255, 255,
        240, 243, 252, 243, 255, 3, 255, 195, 255, 243, 243, 243, 240, 243, 240, 195,
        207, 15, 207, 15, 207, 15, 207, 207, 207, 255, 207, 255, 207, 255, 207, 63,
        255, 192, 252, 195, 240, 207, 192, 255, 192, 255, 240, 207, 252, 195, 255, 192
    };
    unsigned i;
    uint32_t start;
    uint8_t mode = ngp_rom[0x23];
    unsigned catalog = ngp_rom[0x20] | ngp_rom[0x21] << 8, sub = ngp_rom[0x22];

    if (catalog == 0 && sub == 16)          /* Neo-Neo! V1.0 */
        mode = 0x10;
    if (catalog == 4660 && sub == 161)      /* Cool Cool Jam sample */
        mode = 0x10;
    if (catalog == 51 && sub == 33)         /* Dokodemo Mahjong */
        mode = 0x00;

    memset(&ngp, 0, sizeof ngp);
    memset(ngp_ram, 0, sizeof ngp_ram);
    memcpy(ngp.io, io_start, sizeof io_start);
    ngp.io[0xB4] = 0x0A;
    ngp.io[0xB8] = ngp.io[0xB9] = 0xAA;
    ngp.dac[0] = ngp.dac[1] = 0x80;

    start = ngp_rom[0x1C] | ngp_rom[0x1D] << 8 | ngp_rom[0x1E] << 16;
    memcpy(&NGP_VID(0x6C00), &ngp_rom[0x1C], 4);
    memcpy(&NGP_VID(0x6C04), &ngp_rom[0x20], 3);
    memcpy(&NGP_VID(0x6E82), &ngp_rom[0x20], 3);
    memcpy(&NGP_VID(0x6C08), &ngp_rom[0x24], 12);
    NGP_VID(0x6C58) = ngp_flash_type(0);    /* games look here for their save block */
    NGP_VID(0x6C59) = ngp_flash_type(1);
    NGP_VID(0x6C55) = 1;                    /* commercial game */
    NGP_VID(0x6F80) = 0xFF;                 /* battery */
    NGP_VID(0x6F81) = 0x03;
    NGP_VID(0x6F84) = 0x40;                 /* started with the power button */
    NGP_VID(0x6F87) = language;
    NGP_VID(0x6F91) = mode;
    NGP_VID(0x6F95) = mode;
    for (i = 0; i < 0x12; i++) {
        NGP_VID(0x6FB8 + i * 4) = 0xDF;
        NGP_VID(0x6FB9 + i * 4) = 0x23;
        NGP_VID(0x6FBA + i * 4) = 0xFF;
    }

    ngp_gfx_reset();
    ngp.mono = mode ? 0 : 0x80;
    NGP_VID(0x87E2) = ngp.mono;
    memcpy(&NGP_VID(0xA1C0), chars, sizeof chars);

    ngp_snd_reset();
    ngp_z80_reset();
    ngp_flash_reset();
    ngp_cpu_reset(start);
}

void ngp_set_language(int english)
{
    language = english ? 1 : 0;
}

bool ngp_init(const uint8_t *rom, uint32_t size, int sample_rate)
{
    if (size < 0x40 || size > 0x400000)
        return false;
    ngp_rom = rom;
    ngp_rom_size = size;
    ngp_flash_init();
    ngp_snd_init(sample_rate);
    ngp_reset();
    return true;
}
