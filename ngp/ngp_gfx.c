/*
 * Video chip (K1GE/K2GE) of the Neo Geo Pocket, one line at a time.
 *
 * A line is painted from back to front as 8-bit indexes in the colour RAM, so
 * no depth buffer is needed. Order and register timing follow NeoPop / Beetle
 * NGP. See ngp.h for the license.
 */
#include "ngp_int.h"

/* Index in the colour table = word in colour RAM (0x8200-0x83FF):
     0- 63 sprites, 64-127 plane 1, 128-191 plane 2, 240-247 background,
   248-255 outside the window. In black and white mode only 0-7 are used. */
static uint16_t colors[256];
static uint16_t greys[8];

/* Taken over at the end of each line */
static struct {
    uint8_t wx, wy, ww, wh, sx, sy, s1x, s1y, s2x, s2y, swap, bgc, oowc, neg;
} r;

/* 16 pixels before and after the line take what sticks out */
static uint8_t linebuf[16 + NGP_WIDTH + 16] __attribute__((aligned(4)));

static uint8_t used_neg;

static void set_color(unsigned i)
{
    unsigned v = ngp_ram[0x4200 + i * 2] | ngp_ram[0x4201 + i * 2] << 8;

    colors[i] = ngp_color((used_neg ? ~v : v) & 0xFFF);
}

void ngp_gfx_recolor(void)
{
    unsigned i;

    used_neg = r.neg;
    for (i = 0; i < 256; i++)
        set_color(i);
    for (i = 0; i < 8; i++) {
        unsigned v = i << 1 | i << 5 | i << 9;
        greys[i] = ngp_color((used_neg ? v : ~v) & 0xFFF);
    }
}

void ngp_gfx_reset(void)
{
    unsigned i;

    /* the state in which the BIOS starts a game */
    NGP_VID(0x8000) = 0xC0;
    NGP_VID(0x8004) = 0xFF;
    NGP_VID(0x8005) = 0xFF;
    NGP_VID(0x8006) = 0xC6;
    for (i = 0; i < 0x18; i++)
        NGP_VID(0x8100 + i) = i & 3 ? 7 : 0;
    NGP_VID(0x8118) = 0x80;
    NGP_VID(0x83E0) = 0xFF;
    NGP_VID(0x83E1) = 0x0F;
    NGP_VID(0x83F0) = 0xFF;
    NGP_VID(0x83F1) = 0x0F;
    NGP_VID(0x8400) = 0xFF;
    NGP_VID(0x8402) = 0x80;
    ngp_spr_dirty = 1;
    ngp_gfx_latch();
    ngp_gfx_recolor();
}

void NGP_RAMFUNC(ngp_gfx_write)(uint32_t a, uint8_t d)
{
    if (a >= 0x8200 && a < 0x8400) {
        if (NGP_VID(a) == d)
            return;
        NGP_VID(a) = d;
        set_color((a - 0x8200) >> 1);
        return;
    }
    switch (a) {
    case 0x8000: d &= 0xC0; break;
    case 0x8008: case 0x8009: case 0x8010:
        return;                             /* read only */
    case 0x8012: d &= 0x87; break;
    case 0x8030: d &= 0x80; break;
    case 0x8118: d &= 0xC7; break;
    case 0x87E0:
        if (d == 0x52)
            NGPLOG("video reset\n");
        break;
    case 0x87E2:
        /* locked by 0x87F0 */
        if (NGP_VID(0x87F0) != 0xAA)
            return;
        d &= 0x80;
        ngp.mono = d;
        break;
    }
    if (a >= 0x8100 && a < 0x8118)
        d &= 7;
    NGP_VID(a) = d;
}

void NGP_RAMFUNC(ngp_gfx_latch)(void)
{
    r.wx = NGP_VID(0x8002);
    r.wy = NGP_VID(0x8003);
    r.ww = NGP_VID(0x8004);
    r.wh = NGP_VID(0x8005);
    r.sx = NGP_VID(0x8020);
    r.sy = NGP_VID(0x8021);
    r.swap = NGP_VID(0x8030);
    r.s1x = NGP_VID(0x8032);
    r.s1y = NGP_VID(0x8033);
    r.s2x = NGP_VID(0x8034);
    r.s2y = NGP_VID(0x8035);
    r.bgc = NGP_VID(0x8118);
    r.oowc = NGP_VID(0x8012) & 7;
    r.neg = NGP_VID(0x8012) & 0x80;
    if (r.neg != used_neg)
        ngp_gfx_recolor();
}

/* Eight pixels of a character. pal[1..3] are the colours. */
static inline void put8(uint8_t *d, unsigned bits, const uint8_t *pal, bool flip)
{
    unsigned p;

    if (flip) {
        if ((p = bits & 3)) d[0] = pal[p];
        if ((p = (bits >> 2) & 3)) d[1] = pal[p];
        if ((p = (bits >> 4) & 3)) d[2] = pal[p];
        if ((p = (bits >> 6) & 3)) d[3] = pal[p];
        if ((p = (bits >> 8) & 3)) d[4] = pal[p];
        if ((p = (bits >> 10) & 3)) d[5] = pal[p];
        if ((p = (bits >> 12) & 3)) d[6] = pal[p];
        if ((p = bits >> 14)) d[7] = pal[p];
    } else {
        if ((p = bits >> 14)) d[0] = pal[p];
        if ((p = (bits >> 12) & 3)) d[1] = pal[p];
        if ((p = (bits >> 10) & 3)) d[2] = pal[p];
        if ((p = (bits >> 8) & 3)) d[3] = pal[p];
        if ((p = (bits >> 6) & 3)) d[4] = pal[p];
        if ((p = (bits >> 4) & 3)) d[5] = pal[p];
        if ((p = (bits >> 2) & 3)) d[6] = pal[p];
        if ((p = bits & 3)) d[7] = pal[p];
    }
}

/* The same with colours base+1 .. base+3 */
static inline void put8c(uint8_t *d, unsigned bits, unsigned base, bool flip)
{
    unsigned p;

    if (flip) {
        if ((p = bits & 3)) d[0] = base + p;
        if ((p = (bits >> 2) & 3)) d[1] = base + p;
        if ((p = (bits >> 4) & 3)) d[2] = base + p;
        if ((p = (bits >> 6) & 3)) d[3] = base + p;
        if ((p = (bits >> 8) & 3)) d[4] = base + p;
        if ((p = (bits >> 10) & 3)) d[5] = base + p;
        if ((p = (bits >> 12) & 3)) d[6] = base + p;
        if ((p = bits >> 14)) d[7] = base + p;
    } else {
        if ((p = bits >> 14)) d[0] = base + p;
        if ((p = (bits >> 12) & 3)) d[1] = base + p;
        if ((p = (bits >> 10) & 3)) d[2] = base + p;
        if ((p = (bits >> 8) & 3)) d[3] = base + p;
        if ((p = (bits >> 6) & 3)) d[4] = base + p;
        if ((p = (bits >> 4) & 3)) d[5] = base + p;
        if ((p = (bits >> 2) & 3)) d[6] = base + p;
        if ((p = bits & 3)) d[7] = base + p;
    }
}

#define CHARS ((const uint16_t *)(const void *)&ngp_ram[0xA000 - 0x4000])

/* plane 0 or 1; x0..x1 is the visible part */
static void NGP_RAMFUNC(draw_plane)(unsigned plane, unsigned line, int x0, int x1)
{
    unsigned sx = plane ? r.s2x : r.s1x;
    unsigned y = (line + (plane ? r.s2y : r.s1y)) & 255;
    const uint16_t *map = (const uint16_t *)(const void *)
        &ngp_ram[0x5000 + (plane << 11) + ((y >> 3) << 6)];
    const uint8_t *mpal = &ngp_ram[0x4108 + (plane << 3)];
    unsigned row = y & 7;
    unsigned col = ((sx + x0) & 255) >> 3;
    uint8_t *d = linebuf + 16 + x0 - ((sx + x0) & 7);
    uint8_t *end = linebuf + 16 + x1;

    for (; d < end; d += 8, col = (col + 1) & 31) {
        unsigned t = map[col];
        unsigned bits = CHARS[(t & 0x1FF) * 8 + (t & 0x4000 ? 7 - row : row)];
        if (!bits)
            continue;
        if (ngp.mono)
            put8(d, bits, mpal + (t & 0x2000 ? 4 : 0), t & 0x8000);
        else
            put8c(d, bits, 64 + (plane << 6) + ((t >> 7) & 0x3C), t & 0x8000);
    }
}

/* Sprites. Their places are only worked out again when the table was written:
   for every row the sprites that touch it, as a bit mask. */
uint8_t ngp_spr_dirty;
static uint32_t rows[256][2];
static uint8_t spr_x[64], spr_y[64];

static void NGP_RAMFUNC(place_sprites)(void)
{
    const uint8_t *s = &ngp_ram[0x8800 - 0x4000];
    unsigned px = 0, py = 0, i, k;

    ngp_spr_dirty = 0;
    memset(rows, 0, sizeof rows);
    for (i = 0; i < 64; i++, s += 4) {
        unsigned a = s[1];
        uint32_t bit = 1u << (i & 31);

        px = a & 4 ? px + s[2] : s[2];      /* relative to the previous one */
        py = a & 2 ? py + s[3] : s[3];
        spr_x[i] = px;
        spr_y[i] = py;
        if (a & 0x18)
            for (k = 0; k < 8; k++)
                rows[(py + k) & 255][i >> 5] |= bit;
    }
}

typedef struct { int16_t x; uint16_t bits; uint8_t pal, flip; } spr_t;
static spr_t spr[3][64];                    /* by priority, the topmost last */
static uint8_t nspr[3];

/* Collects the sprites of a line */
static void NGP_RAMFUNC(find_sprites)(unsigned line)
{
    unsigned row = (line - r.sy) & 255;
    int w, i;

    nspr[0] = nspr[1] = nspr[2] = 0;
    for (w = 1; w >= 0; w--) {
        uint32_t m = rows[row][w];
        for (i = w * 32 + 31; m; i--, m <<= 1) {
            const uint8_t *s;
            unsigned a, x, y, t;
            spr_t *p;

            if (!(m & 0x80000000u))
                continue;
            s = &ngp_ram[0x8800 - 0x4000 + i * 4];
            a = s[1];
            x = (spr_x[i] + r.sx) & 255;
            if (x >= NGP_WIDTH && x <= 248)
                continue;
            y = (row - spr_y[i]) & 7;
            if (a & 0x40)
                y = 7 - y;
            t = CHARS[(s[0] | (a & 1) << 8) * 8 + y];
            if (!t)
                continue;
            y = ((a >> 3) & 3) - 1;
            p = &spr[y][nspr[y]++];
            p->x = x > 248 ? (int)x - 256 : (int)x;
            p->bits = t;
            p->flip = a & 0x80;
            p->pal = ngp.mono ? (a & 0x20 ? 4 : 0) : (ngp_ram[0x8C00 - 0x4000 + i] & 15) << 2;
        }
    }
}

static void NGP_RAMFUNC(draw_sprites)(unsigned pri)
{
    const spr_t *p = spr[pri - 1], *end = p + nspr[pri - 1];

    for (; p < end; p++) {
        uint8_t *d = linebuf + 16 + p->x;
        if (ngp.mono)
            put8(d, p->bits, &ngp_ram[0x4100 + p->pal], p->flip);
        else
            put8c(d, p->bits, p->pal, p->flip);
    }
}

void NGP_RAMFUNC(ngp_gfx_line)(int line)
{
    uint8_t *out = linebuf + 16;
    unsigned outside = ngp.mono ? r.oowc : 248u + r.oowc;
    int x0 = r.wx, x1 = r.wx + r.ww;

    if (x1 > NGP_WIDTH)
        x1 = NGP_WIDTH;
    if (line < r.wy || line >= r.wy + r.wh || x0 >= x1) {
        memset(out, outside, NGP_WIDTH);
    } else {
        unsigned back = ngp.mono ? ((r.bgc & 0xC0) == 0x80 ? r.bgc & 7u : 0u)
                                 : 240u + (r.bgc & 7);
        memset(out + x0, back, x1 - x0);
        if (ngp_spr_dirty)
            place_sprites();
        find_sprites(line);
        draw_sprites(1);
        draw_plane(r.swap ? 0 : 1, line, x0, x1);
        draw_sprites(2);
        draw_plane(r.swap ? 1 : 0, line, x0, x1);
        draw_sprites(3);
        if (x0 > 0)
            memset(out, outside, x0);
        if (x1 < NGP_WIDTH)
            memset(out + x1, outside, NGP_WIDTH - x1);
    }
    ngp_line_out(line, out, ngp.mono ? greys : colors);
}

bool ngp_gfx_state(ngp_io_t io)
{
    if (!io(&r, sizeof r))
        return false;
    ngp_gfx_recolor();
    ngp_spr_dirty = 1;
    return true;
}
