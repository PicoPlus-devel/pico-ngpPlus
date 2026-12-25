/*
 * Sound of the Neo Geo Pocket: T6W28 (a stereo SN76489), two DACs and the Z80
 * that drives them. See ngp.h for the license. The chip follows the
 * descriptions in Beetle NGP (Blargg's T6W28_Apu) and ares.
 */
#include "ngp_int.h"
#include "z80/z80.h"

/* ---- sound chip --------------------------------------------------------- */

#define FRAC 8                          /* fraction bits of the clock */
#define MAX_SAMPLES 832                 /* one frame at 48 kHz has 801 */

typedef struct {
    int32_t left;                       /* time until the next edge */
    uint16_t period;                    /* in steps of 32 clocks */
    uint8_t out;
    uint8_t vol[2];
} tone_t;

static struct {
    tone_t t[4];                        /* the last one is the noise */
    uint16_t lfsr;
    uint16_t noise_period;              /* tone 2 of the right half */
    uint8_t white, rate;
    uint8_t latch[2];
} chip;

static int16_t buf[MAX_SAMPLES * 2];
static int count;
static int taken;                       /* already given to the application */
static uint32_t step;                   /* clocks per sample */
static uint32_t recip;                  /* 2^30 / step */
static uint32_t next;                   /* clock of the next sample in this frame */
static uint32_t z80_base;               /* clock at which the Z80 slice started */
static int32_t z80_cycles;

/* 2 dB per step */
static const uint8_t volume[16] = {
    64, 51, 40, 32, 25, 20, 16, 13, 10, 8, 6, 5, 4, 3, 2, 0
};

void ngp_snd_init(int rate)
{
    step = ((uint32_t)NGP_CLOCK << FRAC) / rate;
    recip = (1u << 30) / step;
    next = step;
    count = taken = 0;
}

void ngp_snd_reset(void)
{
    int i;

    memset(&chip, 0, sizeof chip);
    chip.lfsr = 0x4000;
    for (i = 0; i < 4; i++)
        chip.t[i].period = 1;
    chip.t[3].period = 0x20;
}

void ngp_snd_frame_start(void)
{
    count = taken = 0;
}

/* Adds one channel to n samples */
static void NGP_RAMFUNC(render_channel)(unsigned ch, int16_t *b, int n)
{
    tone_t *t = &chip.t[ch];
    int32_t per = (int32_t)t->period << (5 + FRAC);
    int32_t left = t->left, stp = step;
    int vl = volume[t->vol[0]], vr = volume[t->vol[1]];
    uint32_t out = t->out;
    int al, ar;

    if (ch < 3 && t->period <= 7) {         /* above hearing: silence */
        while (n--) {
            b[0] -= vl << 6;
            b[1] -= vr << 6;
            b += 2;
        }
        return;
    }
    if (!(vl | vr)) {                       /* only keep the phase */
        left -= n * stp;
        if (left <= 0) {
            unsigned turns = (uint32_t)-left / (uint32_t)per + 1;
            left += (int32_t)turns * per;
            if (ch < 3)
                out ^= turns & 1;
        }
        t->left = left;
        t->out = out;
        return;
    }
    al = out ? vl << 6 : -(vl << 6);
    ar = out ? vr << 6 : -(vr << 6);
    while (n--) {
        left -= stp;
        if (left > 0) {
            b[0] += al;
            b[1] += ar;
        } else {
            /* the output changes within this sample: take the average */
            int32_t rest = stp, high = 0;
            left += stp;
            while (left <= rest) {
                if (out)
                    high += left;
                rest -= left;
                left = per;
                if (ch < 3) {
                    out ^= 1;
                } else {
                    unsigned s = chip.lfsr;
                    out = !(s & 1);
                    chip.lfsr = s >> 1 | ((s ^ (chip.white ? s >> 2 : 0)) & 1) << 14;
                }
            }
            if (out)
                high += rest;
            left -= rest;
            high = (int32_t)((uint32_t)high * recip >> 21) - 256;   /* -256 .. 256 */
            b[0] += high * vl >> 2;
            b[1] += high * vr >> 2;
            al = out ? vl << 6 : -(vl << 6);
            ar = out ? vr << 6 : -(vr << 6);
        }
        b += 2;
    }
    t->left = left;
    t->out = out;
}

static void NGP_RAMFUNC(render)(int n)
{
    int16_t *b = &buf[count * 2];
    int l = ((int)ngp.dac[0] - 128) * 128, r = ((int)ngp.dac[1] - 128) * 128;
    int i;

    for (i = 0; i < n; i++) {
        b[i * 2] = l;
        b[i * 2 + 1] = r;
    }
    if (ngp.psg_on)
        for (i = 0; i < 4; i++)
            render_channel(i, b, n);
    count += n;
}

/* Makes the sound up to a clock in this frame */
void NGP_RAMFUNC(ngp_snd_sync)(uint32_t clk)
{
    int n;

    clk <<= FRAC;
    if (next > clk)
        return;
    n = (clk - next) / step + 1;
    next += n * step;
    if (n > MAX_SAMPLES - count)
        n = MAX_SAMPLES - count;
    render(n);
}

/* The samples made since the last call */
int ngp_audio(const int16_t **out)
{
    int n;

    ngp_snd_sync(ngp.frame_clk);
    *out = &buf[taken * 2];
    n = count - taken;
    taken = count;
    return n;
}

void ngp_snd_frame_end(void)
{
    ngp_snd_sync(ngp.frame_clk);
    next -= ngp.frame_clk << FRAC;
}

void ngp_set_frame_samples(int n)
{
    step = ((uint32_t)NGP_CLOCKS_PER_FRAME << FRAC) / (unsigned)n;
    recip = (1u << 30) / step;
}

static void noise_rate(void)
{
    unsigned p = chip.rate < 3 ? 0x20u << chip.rate : chip.noise_period * 2u;

    chip.t[3].period = p ? p : 2;
}

void NGP_RAMFUNC(ngp_snd_left)(uint8_t d)
{
    unsigned ch;

    if (d & 0x80)
        chip.latch[0] = d;
    ch = (chip.latch[0] >> 5) & 3;
    if (chip.latch[0] & 0x10) {
        chip.t[ch].vol[0] = d & 15;
    } else if (ch < 3) {
        uint16_t *p = &chip.t[ch].period;
        *p = d & 0x80 ? (*p & 0x3F0) | (d & 15) : (*p & 15) | (d & 63) << 4;
    }
}

void NGP_RAMFUNC(ngp_snd_right)(uint8_t d)
{
    unsigned ch;

    if (d & 0x80)
        chip.latch[1] = d;
    ch = (chip.latch[1] >> 5) & 3;
    if (chip.latch[1] & 0x10) {
        chip.t[ch].vol[1] = d & 15;
    } else if (ch == 2) {
        uint16_t *p = &chip.noise_period;
        *p = d & 0x80 ? (*p & 0x3F0) | (d & 15) : (*p & 15) | (d & 63) << 4;
        noise_rate();
    } else if (ch == 3) {
        chip.rate = d & 3;
        chip.white = d & 4;
        chip.lfsr = 0x4000;
        noise_rate();
    }
}

/* ---- Z80 ---------------------------------------------------------------- */

static int irq_vector(int line)
{
    (void)line;
    return 0xFF;
}

void ngp_z80_reset(void)
{
    z80_reset(0);
    z80_set_irq_callback(irq_vector);
    ngp.z80_irq = 0;
    ngp.z80_clk = 0;
}

void NGP_RAMFUNC(ngp_z80_irq)(int on)
{
    if (!ngp.z80_on)
        return;
    ngp.z80_irq = on;
    z80_set_irq_line(0, on ? ASSERT_LINE : CLEAR_LINE);
}

void ngp_z80_nmi(void)
{
    z80_set_nmi_line(ASSERT_LINE);
    z80_set_nmi_line(CLEAR_LINE);
}

/* The Z80 runs at half the clock of the main CPU */
void NGP_RAMFUNC(ngp_z80_run)(int32_t clocks)
{
    ngp.z80_clk += clocks;
    if (ngp.z80_clk < 2)
        return;
    z80_base = ngp.frame_clk;
    z80_cycles = ngp.z80_clk >> 1;
    ngp.z80_clk -= z80_execute(z80_cycles) * 2;
}

/* Reads outside the 4 KB of RAM */
int ngp_z80_read(unsigned a)
{
    return a == 0x8000 ? ngp.comm : 0;
}

void NGP_RAMFUNC(cpu_writemem16)(int a, int d)
{
    if (a < 0x1000) {
        ngp_ram[0x3000 + a] = d;
        return;
    }
    switch (a) {
    case 0x4000:
    case 0x4001: {
        int32_t done = z80_cycles - z80_ICount;
        ngp_snd_sync(z80_base + (done > 0 ? done * 2 : 0));
        if (a & 1)
            ngp_snd_left(d);
        else
            ngp_snd_right(d);
        break;
    }
    case 0x8000:
        ngp.comm = d;
        break;
    case 0xC000:
        ngp_irq_raise(6, 0x0C);
        break;
    }
}

/* Any output acknowledges the interrupt */
void cpu_writeport(int port, int d)
{
    (void)port;
    (void)d;
    ngp_z80_irq(0);
}

int cpu_readport(int port)
{
    (void)port;
    return 0;
}

bool ngp_snd_state(ngp_io_t io, bool load)
{
    if (!io(&chip, sizeof chip) || !io(&next, sizeof next)
        || !io(z80_context(), z80_get_context(NULL)))
        return false;
    if (load)
        z80_set_irq_callback(irq_vector);       /* an address, may have moved */
    return true;
}
