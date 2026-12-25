/*
 * Neo Geo Pocket / Neo Geo Pocket Color core for pico-ngpPlus.
 *
 * The TLCS-900/H instruction handlers come from RACE (Judge_, Flavor, Thor and
 * others). The memory map, start values and BIOS replacement follow NeoPop /
 * Beetle NGP (neopop_uk, Mednafen Team). Bus clock, timer and flip-flop
 * behaviour follow the description in ares.
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the Free
 * Software Foundation; either version 2 of the License, or (at your option)
 * any later version.
 */
#ifndef NGP_H
#define NGP_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NGP_WIDTH          160
#define NGP_HEIGHT         152
#define NGP_LINES          199
#define NGP_CLOCK          6144000
#define NGP_CLOCKS_PER_LINE 515
#define NGP_CLOCKS_PER_FRAME (NGP_LINES * NGP_CLOCKS_PER_LINE)

/* Input bits, as the console has them at 0x6F82 */
#define NGP_UP      0x01
#define NGP_DOWN    0x02
#define NGP_LEFT    0x04
#define NGP_RIGHT   0x08
#define NGP_A       0x10
#define NGP_B       0x20
#define NGP_OPTION  0x40

/* The ROM is only read, never written. It may be in flash. */
bool ngp_init(const uint8_t *rom, uint32_t size, int sample_rate);
void ngp_reset(void);

/* Language of the console: 0 = Japanese, 1 = English */
void ngp_set_language(int english);

/* Runs one frame of 199 lines. Every visible line goes through ngp_line_out(). */
void ngp_run_frame(uint8_t input, bool draw);

/* Sound made since the last call: interleaved stereo, returns the number of sample
   pairs. Call it at least once after each frame; it may also be called from
   ngp_line_out(), to get the sound of a frame in pieces. */
int ngp_audio(const int16_t **samples);
/* How many samples a frame has from now on, to follow the clock of the sound output */
void ngp_set_frame_samples(int n);

/* Supplied by the application ------------------------------------------- */

/* A finished line: 160 indexes in the colour table (valid until the next call). */
void ngp_line_out(int line, const uint8_t *pix, const uint16_t *colors);
/* Converts a 12-bit colour (B<<8 | G<<4 | R) to the pixel format of the display */
uint16_t ngp_color(uint16_t bgr444);
/* year (0-99), month, day, hour, minute, second, day of the week */
void ngp_get_time(uint8_t t[7]);
/* Memory for changed cartridge pages. Never freed while a game runs. NULL = none left. */
void *ngp_flash_alloc(size_t size);

/* Cartridge flash (game saves) ------------------------------------------- */

typedef struct {
    uint32_t programs;      /* bytes written by the game */
    uint32_t erases;        /* erased blocks */
    uint32_t pages;         /* 256-byte pages kept in memory */
    uint32_t blocks;        /* 64 KB blocks with a page table */
    uint32_t lost;          /* bytes that found no memory */
} ngp_flash_stats_t;
extern ngp_flash_stats_t ngp_flash_stats;
/* Set on every change, cleared by the application when it has saved. */
extern volatile bool ngp_flash_dirty;

/* Writes the changed flash blocks in the .ngf format of RACE and NeoPop through
   the callback. Returns false when the callback did. */
bool ngp_flash_save(bool (*put)(const void *data, uint32_t len));
/* Reads them back; call it after ngp_init(). */
bool ngp_flash_load(bool (*get)(void *data, uint32_t len));

/* Save states -------------------------------------------------------------- */

/* Between two frames only. A state contains the changed parts of the cartridge. */
bool ngp_state_save(bool (*put)(const void *data, uint32_t len));
/* False: not a state of this game (nothing changed) or unreadable (game restarted). */
bool ngp_state_load(bool (*get)(void *data, uint32_t len));

#ifdef __cplusplus
}
#endif
#endif
