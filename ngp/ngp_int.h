/* Internals of the Neo Geo Pocket core. See ngp.h for origin and license. */
#ifndef NGP_INT_H
#define NGP_INT_H

#include "ngp.h"
#include <string.h>

/* Code that runs from RAM on the microcontroller */
#ifndef NGP_RAMFUNC
#if defined(PICO_BUILD) || defined(PICO_ON_DEVICE)
#include "pico.h"
#define NGP_RAMFUNC(name) __not_in_flash_func(name)
#else
#define NGP_RAMFUNC(name) name
#endif
#endif

#if defined(NGPLOG)
/* defined by a test */
#elif defined(NGP_TRACE)
#include <stdio.h>
#define NGPLOG(...) fprintf(stderr, __VA_ARGS__)
#else
#define NGPLOG(...) ((void)0)
#endif

/* ---- TLCS-900/H --------------------------------------------------------- */

typedef struct cpu {
    const uint8_t *pc;          /* next instruction byte */
    uintptr_t pcdelta;          /* pc - pcdelta = address on the console */
    int32_t icount;             /* clocks left in this slice */
    uint32_t mem;               /* address operand */
    uint32_t memL;              /* memory operand */
    uint16_t memW;
    uint8_t memB;
    uint8_t opcode;
    union { uint8_t *b; uint16_t *w; uint32_t *l; } rp;    /* register operand */
    uint32_t sr;
    uint8_t lastbyte;
    uint8_t f2;                 /* F' */
    uint8_t shift;              /* clock gear: the CPU takes its clocks << shift */
    uint8_t halted;
    uint8_t *cB[8];             /* W A B C D E H L of the current bank */
    void *cR[8];                /* (X)WA (X)BC (X)DE (X)HL (X)IX (X)IY (X)IZ (X)SP */
    uint8_t *rbase[16];         /* register code >> 4 */
    uint32_t r[20];             /* four banks of four, then XIX XIY XIZ XSP */
    uint32_t dummy[4];          /* for register codes that do not exist */
    uint32_t cr[16];            /* control registers: DMA source, destination, count and mode */
    /* detection of waiting loops */
    const uint8_t *loop_pc;
    int32_t loop_ic, loop_turn;
    uint32_t loop_r[20];
    uint16_t loop_sr;
    uint8_t loop_n;
    uint8_t effect;             /* something was written, or a read changes by itself */
} cpu_t;

#define R_XSP 19

extern cpu_t ngp_cpu;

void ngp_cpu_reset(uint32_t pc);
void ngp_cpu_run(void);         /* until icount <= 0 */
void ngp_cpu_banks(cpu_t *c);   /* after a change of SR */
void ngp_cpu_setpc(cpu_t *c, uint32_t addr);
void ngp_cpu_relink(uint32_t pc);   /* pointers after loading a state */

/* Provided by the memory unit */
uint32_t ngp_r8(uint32_t a);
uint32_t ngp_r16(uint32_t a);
uint32_t ngp_r32(uint32_t a);
void ngp_w8(uint32_t a, uint32_t d);
void ngp_w16(uint32_t a, uint32_t d);
void ngp_w32(uint32_t a, uint32_t d);
const uint8_t *ngp_code(uint32_t a);
void ngp_irq_poll(void);        /* the interrupt mask changed */
void ngp_bios_call(unsigned n);
int ngp_bios_entry(uint32_t a);
void ngp_soft_int(cpu_t *c, unsigned n);

/* ---- machine ------------------------------------------------------------ */

typedef struct {
    int32_t slice;              /* icount at the start of the slice */
    int32_t line_left;          /* clocks until the end of the line */
    uint32_t frame_clk;         /* clocks since the start of the frame */
    int32_t z80_clk;            /* clocks the Z80 is behind */
    uint32_t prescaler;
    uint32_t irq_pending;       /* bit = interrupt number */
    uint16_t timer[4];          /* up counters */
    uint8_t ff1, ff3;
    uint8_t line;
    uint8_t in_sync;
    uint8_t irq_check;
    uint8_t z80_on, psg_on, z80_irq;
    uint8_t comm;
    uint8_t mono;
    uint8_t input;
    uint8_t dac[2];
    uint8_t io[256];
} ngp_t;

extern ngp_t ngp;
extern uint8_t ngp_ram[0x8000];     /* 0x4000-0xBFFF: RAM, Z80 RAM, video */
#define NGP_VID(a) ngp_ram[(a) - 0x4000]

extern const uint8_t *ngp_rom;
extern uint32_t ngp_rom_size;

void ngp_sync(void);            /* brings timers, Z80 and sound up to the CPU */
void ngp_irq_raise(unsigned irq, unsigned dmavec);

/* ---- video -------------------------------------------------------------- */

void ngp_gfx_reset(void);
extern uint8_t ngp_spr_dirty;       /* the sprite table was written */
void ngp_gfx_write(uint32_t a, uint8_t d);      /* 0x8000-0x87FF */
void ngp_gfx_latch(void);
void ngp_gfx_line(int line);
void ngp_gfx_recolor(void);     /* whole colour table */

/* ---- sound -------------------------------------------------------------- */

void ngp_snd_init(int rate);
void ngp_snd_reset(void);
void ngp_snd_sync(uint32_t clk);        /* renders up to this clock of the frame */
void ngp_snd_left(uint8_t d);
void ngp_snd_right(uint8_t d);
void ngp_snd_frame_start(void);
void ngp_snd_frame_end(void);

void ngp_z80_reset(void);
void ngp_z80_run(int32_t clocks);
void ngp_z80_irq(int on);
void ngp_z80_nmi(void);

/* ---- save states ---------------------------------------------------------- */

/* Reads or writes one piece of the state */
typedef bool (*ngp_io_t)(void *data, uint32_t len);
bool ngp_gfx_state(ngp_io_t io);
bool ngp_snd_state(ngp_io_t io, bool load);
bool ngp_flash_state(ngp_io_t io);

/* ---- cartridge flash ---------------------------------------------------- */

extern uint8_t ngp_flash_special;       /* reads need ngp_flash_read() */
unsigned ngp_flash_type(int chip);
void ngp_flash_init(void);
void ngp_flash_reset(void);
void ngp_flash_clear(void);
uint32_t ngp_flash_read(uint32_t off);
void ngp_flash_write(uint32_t off, uint8_t d);          /* bus write: commands */
void ngp_flash_program(uint32_t off, uint8_t d);        /* BIOS */
void ngp_flash_erase_block(int chip, int block);
void ngp_flash_erase_chip(int chip);

#endif
