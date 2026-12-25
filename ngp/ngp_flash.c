/*
 * Cartridge flash. Games save into their own cartridge, so the chips must be
 * writable, but the ROM image is not. Every changed 256-byte page is kept in
 * memory instead. The commands and the .ngf format follow RACE and NeoPop.
 */
#include "ngp_int.h"

#define PAGE        256
#define CHUNK       16              /* pages per allocation */
#define MAX_CHUNKS  256             /* 1 MB; no game is known to change more than 34 KB */
#define PAGE_ROM    0
#define PAGE_ERASED 1
#define PAGE_FIRST  2

uint8_t ngp_flash_special;
ngp_flash_stats_t ngp_flash_stats;
volatile bool ngp_flash_dirty;

static uint16_t *map[64];           /* per 64 KB: 256 page numbers */
static uint8_t *chunk[MAX_CHUNKS];
static uint32_t pages;              /* pages in use */
static bool changed;                /* any page differs from the ROM */
static uint8_t cmd[2], cmdmode[2];

enum { M_READ, M_ID, M_PROGRAM };

void ngp_flash_init(void)
{
    /* The memory comes from the application and is released by it */
    memset(map, 0, sizeof map);
    memset(chunk, 0, sizeof chunk);
    memset(&ngp_flash_stats, 0, sizeof ngp_flash_stats);
    pages = 0;
    changed = false;
    ngp_flash_dirty = false;
    ngp_flash_reset();
}

void ngp_flash_reset(void)
{
    cmd[0] = cmd[1] = 0;
    cmdmode[0] = cmdmode[1] = M_READ;
    ngp_flash_special = changed;
}

static uint8_t *page_ptr(unsigned n)
{
    n -= PAGE_FIRST;
    return chunk[n / CHUNK] + (n % CHUNK) * PAGE;
}

/* Size of the chip this offset is on, 0 = none */
static uint32_t chip_size(int chip)
{
    uint32_t left = chip ? (ngp_rom_size > 0x200000 ? ngp_rom_size - 0x200000 : 0) : ngp_rom_size;

    if (!left)
        return 0;
    return left <= 0x80000 ? 0x80000 : left <= 0x100000 ? 0x100000 : 0x200000;
}

/* As the BIOS stores it: 0 = no chip, 1 = 4, 2 = 8, 3 = 16 Mbit */
unsigned ngp_flash_type(int chip)
{
    uint32_t size = chip_size(chip);

    return !size ? 0 : size == 0x80000 ? 1 : size == 0x100000 ? 2 : 3;
}

/* Block number to its place on the chip. The last 64 KB are split up. */
static bool block_range(int chip, unsigned block, uint32_t *start, uint32_t *len)
{
    static const uint16_t top[5] = { 0x000, 0x080, 0x0A0, 0x0C0, 0x100 };
    uint32_t size = chip_size(chip);
    unsigned last = size / 0x10000 - 1;

    if (!size || block > last + 3)
        return false;
    if (block < last) {
        *start = block * 0x10000;
        *len = 0x10000;
    } else {
        block -= last;
        *start = last * 0x10000 + top[block] * 256;
        *len = (top[block + 1] - top[block]) * 256;
    }
    if (chip)
        *start += 0x200000;
    return true;
}

static uint32_t NGP_RAMFUNC(data_read)(uint32_t off)
{
    const uint16_t *m = map[(off >> 16) & 63];
    unsigned p;

    if (off >= ngp_rom_size)
        return 0;
    if (!m || (p = m[(off >> 8) & 255]) == PAGE_ROM)
        return ngp_rom[off];
    return p == PAGE_ERASED ? 0xFF : page_ptr(p)[off & 255];
}

uint32_t NGP_RAMFUNC(ngp_flash_read)(uint32_t off)
{
    int chip = off >> 21;

    if (cmdmode[chip] == M_ID) {
        switch (off & 3) {
        case 0: return 0x98;                                    /* Toshiba */
        case 1: return chip_size(chip) == 0x80000 ? 0xAB : chip_size(chip) == 0x100000 ? 0x2C : 0x2F;
        case 2: return 0x02;                                    /* not protected */
        default: return 0x80;
        }
    }
    return data_read(off);
}

/* Memory for the next new page */
static bool room(void)
{
    uint32_t n = pages / CHUNK;

    if (n >= MAX_CHUNKS)
        return false;
    if (!chunk[n])
        chunk[n] = ngp_flash_alloc(CHUNK * PAGE);
    return chunk[n] != NULL;
}

static uint16_t *get_map(uint32_t off)
{
    uint16_t **m = &map[(off >> 16) & 63];

    if (!*m) {
        *m = ngp_flash_alloc(256 * sizeof(uint16_t));
        if (*m) {
            memset(*m, 0, 256 * sizeof(uint16_t));
            ngp_flash_stats.blocks++;
        }
    }
    return *m;
}

static void set_byte(uint32_t off, unsigned d, bool and)
{
    uint16_t *m;
    unsigned p, old;

    if (off >= ngp_rom_size)
        return;
    ngp_flash_stats.programs++;
    old = data_read(off);
    if (and)
        d &= old;
    if (d == old)
        return;
    m = get_map(off);
    if (!m) {
        ngp_flash_stats.lost++;
        return;
    }
    p = m[(off >> 8) & 255];
    if (p < PAGE_FIRST) {
        uint8_t *dst;
        if (!room()) {
            ngp_flash_stats.lost++;
            return;
        }
        dst = page_ptr(pages + PAGE_FIRST);
        if (p == PAGE_ERASED)
            memset(dst, 0xFF, PAGE);
        else
            memcpy(dst, ngp_rom + (off & ~255u), PAGE);
        p = pages++ + PAGE_FIRST;
        m[(off >> 8) & 255] = p;
        ngp_flash_stats.pages = pages;
    }
    page_ptr(p)[off & 255] = d;
    changed = true;
    ngp_flash_special = 1;
    ngp_flash_dirty = true;
}

void ngp_flash_program(uint32_t off, uint8_t d)
{
    set_byte(off, d, false);
}

void ngp_flash_erase_block(int chip, int block)
{
    uint32_t off, len;

    if (!block_range(chip, block, &off, &len))
        return;
    NGPLOG("erase chip %d block %d\n", chip, block);
    ngp_flash_stats.erases++;
    for (; len && off < ngp_rom_size; len -= PAGE, off += PAGE) {
        uint16_t *m = get_map(off);
        unsigned p;
        if (!m) {
            ngp_flash_stats.lost += PAGE;
            continue;
        }
        p = m[(off >> 8) & 255];
        if (p >= PAGE_FIRST)
            memset(page_ptr(p), 0xFF, PAGE);
        else
            m[(off >> 8) & 255] = PAGE_ERASED;
    }
    changed = true;
    ngp_flash_special = 1;
    ngp_flash_dirty = true;
}

void ngp_flash_erase_chip(int chip)
{
    /* A game that does this would destroy itself */
    (void)chip;
    NGPLOG("erase chip %d ignored\n", chip);
}

static int block_of(int chip, uint32_t off)
{
    unsigned b;
    uint32_t start, len;

    for (b = 0; block_range(chip, b, &start, &len); b++)
        if (off >= start && off < start + len)
            return b;
    return -1;
}

void ngp_flash_write(uint32_t off, uint8_t d)
{
    int chip = off >> 21;
    uint32_t a = off & 0x7FFF;

    if (cmdmode[chip] == M_PROGRAM) {
        set_byte(off, d, true);
        cmdmode[chip] = M_READ;
        cmd[chip] = 0;
    } else if (d == 0xF0) {
        cmdmode[chip] = M_READ;
        cmd[chip] = 0;
    } else {
        switch (cmd[chip]) {
        case 0:
        case 3:
            cmd[chip] = (a == 0x5555 && d == 0xAA) ? cmd[chip] + 1 : 0;
            break;
        case 1:
        case 4:
            cmd[chip] = (a == 0x2AAA && d == 0x55) ? cmd[chip] + 1 : 0;
            break;
        case 2:
            cmd[chip] = 0;
            if (a != 0x5555)
                break;
            if (d == 0x80)
                cmd[chip] = 3;
            else if (d == 0x90)
                cmdmode[chip] = M_ID;
            else if (d == 0xA0)
                cmdmode[chip] = M_PROGRAM;
            break;
        case 5:
            cmd[chip] = 0;
            if (d == 0x30) {
                int b = block_of(chip, off);
                if (b >= 0)
                    ngp_flash_erase_block(chip, b);
            } else if (d == 0x10 && a == 0x5555)
                ngp_flash_erase_chip(chip);
            break;
        }
    }
    ngp_flash_special = changed || cmdmode[0] == M_ID || cmdmode[1] == M_ID;
}

/* ---- .ngf files ---------------------------------------------------------- */

typedef struct { uint16_t version, blocks; uint32_t length; } ngf_head_t;
typedef struct { uint32_t addr, len; } ngf_block_t;

static bool block_changed(uint32_t off, uint32_t len)
{
    for (; len; len -= PAGE, off += PAGE) {
        const uint16_t *m = map[(off >> 16) & 63];
        if (m && m[(off >> 8) & 255])
            return true;
    }
    return false;
}

bool ngp_flash_save(bool (*put)(const void *, uint32_t))
{
    ngf_head_t h = { 0x53, 0, sizeof(ngf_head_t) };
    int pass, chip;
    unsigned b;
    uint32_t off, len;

    for (pass = 0; pass < 2; pass++) {
        if (pass && !put(&h, sizeof h))
            return false;
        for (chip = 0; chip < 2; chip++)
            for (b = 0; block_range(chip, b, &off, &len); b++) {
                ngf_block_t bh;
                if (!block_changed(off, len))
                    continue;
                if (!pass) {
                    h.blocks++;
                    h.length += sizeof bh + len;
                    continue;
                }
                bh.addr = off + (chip ? 0x600000 : 0x200000);
                bh.len = len;
                if (!put(&bh, sizeof bh))
                    return false;
                for (; len; len -= PAGE, off += PAGE) {
                    const uint16_t *m = map[(off >> 16) & 63];
                    unsigned p = m ? m[(off >> 8) & 255] : PAGE_ROM;
                    static const uint8_t ff[16] = {
                        255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255
                    };
                    if (p == PAGE_ERASED || off >= ngp_rom_size) {
                        for (p = 0; p < PAGE; p += sizeof ff)
                            if (!put(ff, sizeof ff))
                                return false;
                    } else if (!put(p == PAGE_ROM ? ngp_rom + off : page_ptr(p), PAGE))
                        return false;
                }
            }
    }
    return true;
}

/* Reads one whole page. Pages that are erased or equal to the ROM take no memory. */
static bool load_page(uint32_t off, bool (*get)(void *, uint32_t))
{
    uint16_t *m = get_map(off);
    unsigned p = m ? m[(off >> 8) & 255] : 0, i;
    uint8_t *d;

    if (p < PAGE_FIRST) {
        p = 0;
        if (!m || !room()) {                    /* no memory: skip it */
            uint8_t skip[32];
            for (i = 0; i < PAGE; i += sizeof skip)
                if (!get(skip, sizeof skip))
                    return false;
            ngp_flash_stats.lost += PAGE;
            return true;
        }
    }
    d = page_ptr(p ? p : pages + PAGE_FIRST);
    if (!get(d, PAGE))
        return false;
    if (!p) {
        if (!memcmp(d, ngp_rom + off, PAGE)) {
            m[(off >> 8) & 255] = PAGE_ROM;
            return true;
        }
        for (i = 0; i < PAGE && d[i] == 0xFF; i++)
            ;
        if (i == PAGE) {
            m[(off >> 8) & 255] = PAGE_ERASED;
        } else {
            m[(off >> 8) & 255] = pages++ + PAGE_FIRST;
            ngp_flash_stats.pages = pages;
        }
    }
    changed = true;
    ngp_flash_special = 1;
    return true;
}

bool ngp_flash_load(bool (*get)(void *, uint32_t))
{
    ngf_head_t h;
    ngf_block_t bh;
    bool dirty = ngp_flash_dirty;

    if (!get(&h, sizeof h) || h.version != 0x53 || h.blocks > 70)
        return false;
    while (h.blocks--) {
        uint32_t off;
        if (!get(&bh, sizeof bh) || bh.len > 0x10000)
            return false;
        off = bh.addr - (bh.addr >= 0x800000 ? 0x600000 : 0x200000);
        if (off >= 0x400000)
            return false;
        while (bh.len) {
            uint32_t n = PAGE, i;
            if (!(off & (PAGE - 1)) && bh.len >= PAGE && off + PAGE <= ngp_rom_size) {
                if (!load_page(off, get))
                    return false;
            } else {
                uint8_t b[16];
                n = bh.len < sizeof b ? bh.len : sizeof b;
                if (!get(b, n))
                    return false;
                for (i = 0; i < n; i++)
                    set_byte(off + i, b[i], false);
            }
            off += n;
            bh.len -= n;
        }
    }
    memset(&ngp_flash_stats, 0, offsetof(ngp_flash_stats_t, pages));
    ngp_flash_dirty = dirty;
    return true;
}

/* The unchanged cartridge again; the memory is kept for new pages */
void ngp_flash_clear(void)
{
    unsigned i;

    for (i = 0; i < 64; i++)
        if (map[i])
            memset(map[i], 0, 256 * sizeof(uint16_t));
    pages = 0;
    changed = false;
    ngp_flash_reset();
}

bool ngp_flash_state(ngp_io_t io)
{
    if (!io(cmd, sizeof cmd) || !io(cmdmode, sizeof cmdmode))
        return false;
    ngp_flash_special = changed || cmdmode[0] != M_READ || cmdmode[1] != M_READ;
    return true;
}
