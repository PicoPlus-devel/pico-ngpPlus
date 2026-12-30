/*
 * Pico-NGP+: Neo Geo Pocket and Neo Geo Pocket Color on the Raspberry Pi Pico and Pico 2.
 *
 * The console itself is in ngp/ (see ngp/ngp.h). This file connects it to the display, the
 * sound outputs, the controllers and the menu of pico_shared.
 *
 * This program is free software; you can redistribute it and/or modify it under the terms of
 * the GNU General Public License as published by the Free Software Foundation; either version
 * 2 of the License, or (at your option) any later version.
 */
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include "pico/stdlib.h"
#include "hardware/clocks.h"
#include "hardware/divider.h"
#include "hardware/vreg.h"
#include "ff.h"
#include "tusb.h"
#include "gamepad.h"
#include "gpio_gamepad.h"
#include "pwm_audio.h"
#include "menu.h"
#include "nespad.h"
#include "wiipad.h"
#include "FrensHelpers.h"
// pico-bootLoader attract mode may start this application with a random game from here
// (bootloader builds only, see pico_shared/attract.h).
FRENS_ATTRACT_DIRS("/roms/NGP");
#include "settings.h"
#include "FrensFonts.h"
#include "menu_settings.h"
#include "mytypes.h"
#include "rtc.h"
#include "vumeter.h"
#include "ngp/ngp.h"
#include "state.h"

static constexpr uint32_t CPUFreqKHz = 252000;
#define SAMPLE_RATE 44100

// A bezel around the picture: only with a framebuffer of the whole screen, which every RP2350 board has
#if PICO_RP2350
#define NGP_BEZEL 1
#else
#define NGP_BEZEL 0
#endif

// Options of the settings menu: 1 = shown, 0 = hidden. Exit, reset and save states always
// appear while a game runs.
const int8_t g_settings_visibility_ngp[MOPT_COUNT] = {
    [MOPT_EXIT_GAME]               = 0,                    // Exit Game, or back to menu. Always visible when in-game.
    [MOPT_RESET_GAME]              = 0,                    // Reset Game
    [MOPT_REBOOT_TO_LOADER]        = BOOTLOADER_BUILD,     // Return to emuLoader picker (only when built for the loader)
    [MOPT_SAVE_RESTORE_STATE]      = 0,                    // Save / Restore State
    [MOPT_SCREENMODE]              = 1,                    // Screen Mode
    [MOPT_SCANLINES]               = 0,                    // Scanlines toggle (superseded by Screen Mode)
    [MOPT_SCANLINE_TYPE]           = HSTX,                 // Scanline Type (HSTX only)
    [MOPT_FPS_OVERLAY]             = 1,                    // FPS Overlay
    [MOPT_AUDIO_ENABLE]            = 0,                    // Audio Enable
    [MOPT_FRAMESKIP]               = 0,                    // Frame Skip
    [MOPT_DISPLAY_MODE]            = HSTX && ENABLEDVI,    // Display Mode (HDMI or DVI, only when HSTX is enabled, because non-HSTX builds always use HDMI)
    [MOPT_EXTERNAL_AUDIO]          = EXT_AUDIO_IS_ENABLED, // External Audio
    [MOPT_FONT_COLOR]              = 1,                    // Font Color
    [MOPT_FONT_BACK_COLOR]         = 1,                    // Font Back Color
    [MOPT_FRUITJAM_VUMETER]        = ENABLE_VU_METER,      // VU Meter
    [MOPT_VOLUME_CONTROL]          = FRENS_VOLUME_CONTROL, // Volume (DAC or PWM output)
    [MOPT_DMG_PALETTE]             = 0,                    // DMG Palette (Game Boy only)
    [MOPT_BORDER_MODE]             = NGP_BEZEL,            // Border Mode: the bezel of the game or the console
    [MOPT_RAPID_FIRE_ON_A]         = 0,                    // Rapid Fire on A
    [MOPT_RAPID_FIRE_ON_B]         = 0,                    // Rapid Fire on B
    [MOPT_AUTO_INSERT_FDS_DISK_A]  = 0,                    // Auto Insert Disk A (NES only)
    [MOPT_AUTO_SWAP_FDS_DISK]      = 0,                    // Auto Swap FDS (NES only)
    [MOPT_FDS_DISK_SWAP]           = 0,                    // FDS Disk Swap (NES only)
    [MOPT_OVERCLOCK]               = 0,                    // Overclock (CPU high clock toggle)
    [MOPT_FM_AUDIO]                = 0,                    // YM2413 FM (SMS only)
    [MOPT_ENTER_BOOTSEL_MODE]      = 1,                    // Enter bootsel mode
    [MOPT_CONTROLLER_TEST]         = 1,                    // Controller Test
    // Recent Games is rom-browser only and menu.cpp forces it visible on >= 0.
    // Set to -1 to hide it.
    [MOPT_RECENT_GAMES]            = 1,                    // Recent Games
    [MOPT_USB_DRIVE_MODE]          = 0,                    // USB Drive Mode (menu.cpp force-shows this in the rom browser)
    [MOPT_CASSETTE]                = 0,                    // Cassette (TI-99/4A only)
    [MOPT_DISK]                    = 0,                    // Disk (TI-99/4A only)
    [MOPT_SERIAL_KEYBOARD]         = 0,                    // Serial keyboard (TI-99/4A only)
    [MOPT_SPRITE_LIMIT]            = 0,                    // Sprite Limit (NES only)
    [MOPT_MENU_OVERSCAN]           = 0,                    // Overscan in menu (menu.cpp force-shows this below the menu colors)
    [MOPT_GENESIS_PAD]             = 0,                    // Genesis pad type (Genesis only)
    [MOPT_NES_PALETTE]             = 0,                    // Palette (NES only)
    [MOPT_BUTTON_LAYOUT]           = 1,                    // NES or SNES: B and A on a SNES pad's B and A, or its Y and B
};
const uint8_t g_available_screen_modes_ngp[] = {
    0, // SCANLINE_8_7
    0, // NOSCANLINE_8_7
    1, // SCANLINE_1_1
    1  // NOSCANLINE_1_1
};

extern const unsigned char EmuOverlay_444[];
extern const unsigned char EmuOverlay_555[];
#if HSTX && HSTX_ZOOM
#include "side_bezel.h"
extern "C" const side_bezel_t SideBezelNGP;
#define SIDE_BEZEL &SideBezelNGP // beside a magnified picture, in place of the console
#else
#define SIDE_BEZEL nullptr
#endif

char *romName;
bool isFatalError = false;
static bool showSettings = false;
static bool loadSaveStateMenu = false;
static SaveStateTypes quickSaveAction = SaveStateTypes::NONE;
static int framesBeforeAutoState = 0;
static bool reset = false;
static bool resetGame = false;
static uint8_t gameButtons = 0; // NGP_*

// The 160x152 picture in the middle of 320x240
#define MARGINTOP 44
#define MARGINBOTTOM 44
#define LEFTMARGIN 80

#if WII_PIN_SDA >= 0 and WII_PIN_SCL >= 0
static uint16_t wiipad_raw_cached = 0; // read once per frame
#endif

// ---- frame rate ----------------------------------------------------------------------------

#define FPS_LINE 4 // first picture line with the digits, left of the picture
#define FPS_X 40
#if EMU_FRAME_STATS
// Below the frame rate: average and longest emulation time of the last second (ms)
#define FPS_ROWS 3
#else
#define FPS_ROWS 1
#endif
#define FPS_COLS 4
static char fpsString[FPS_ROWS][FPS_COLS + 1];
static uint32_t start_tick_us = 0;
static uint32_t fps = 0;
static int fpsX = FPS_X;
#if EMU_FRAME_STATS
static uint32_t waitUs, statSum, statMax, statFrames; // waitUs: for a free line buffer
static uint32_t restMax, frameEnd;                    // the longest time between two frames
static char statText[112];                            // on its way to the serial port
static unsigned statPos;

// printf() waits until the text is out, 5 ms for a line of 55 characters. That is longer than
// the queue of lines for the display lasts, so the text goes in pieces that fit in the FIFO.
static void sendStats()
{
#if LIB_PICO_STDIO_UART
    while (statText[statPos] && uart_is_writable(uart_default))
        uart_get_hw(uart_default)->dr = statText[statPos++];
#else
    if (statText[statPos])
        printf("%s", statText);
    statText[statPos = 0] = 0;
#endif
}

static void msText(char *s, uint32_t us)
{
    us = std::min(us, 99900ul);
    s[0] = us >= 10000 ? '0' + us / 10000 : ' ';
    s[1] = '0' + us / 1000 % 10;
    s[2] = '.';
    s[3] = '0' + us / 100 % 10;
}
#endif

static void __not_in_flash_func(drawFps)(uint16_t *px, unsigned row)
{
    const char *text = fpsString[row >> 3];
    px += fpsX;
    for (int i = 0; i < FPS_COLS && text[i]; i++)
    {
        char slice = getcharslicefrom8x8font(text[i], row & 7);
        for (int bit = 0; bit < 8; bit++, slice >>= 1)
            *px++ = slice & 1 ? 0 : 0xFFF;
    }
}

// ---- settings of this emulator -------------------------------------------------------------
//
// Picture size: Normal, or 3x: every pixel on 3x3 of the 640x480 screen (480x456). The HSTX
// scan-out magnifies the picture where it already is in the framebuffer (hstx_setZoom), so no
// buffer is added. On the RP2040 LCD the line engine stretches the columns and
// ngp_line_out() repeats lines: 240x228 on 320x240. PicoDVI cannot do this. The zoom is off
// while a menu is shown. SELECT + A or B changes it; that is saved when the settings menu
// opens and when the game ends.
//
// Kept in a file of its own as "name=value" lines, so the shared settings file stays as it is.
#define NGP_SETTINGS_FILE "/settings_NGPx.dat"
#if (HSTX && HSTX_ZOOM) || FRENS_LCD_LINES
#define NGP_ZOOM 1
#else
#define NGP_ZOOM 0
#endif
static const char *const zoomNames[] = {"Normal", "3x"};
static const char *const languageNames[] = {"English", "Japanese"};
#if FRENS_LCD || FRENS_LCD_LINES
#define ZOOM_DEFAULT 1 // a small screen
#else
#define ZOOM_DEFAULT 0
#endif
static int zoomChoice = ZOOM_DEFAULT, zoomSaved = ZOOM_DEFAULT;
static int language = 0, languageSaved = 0; // of the console, used at the start of a game

static void ngp_settings_save()
{
    if (zoomChoice == zoomSaved && language == languageSaved)
        return;
    char text[40];
    const int n = snprintf(text, sizeof(text), "zoom=%d\nlanguage=%d\n", zoomChoice, language);
    FIL *fil = (FIL *)Frens::f_malloc(sizeof(FIL));
    UINT bw;
    if (f_open(fil, NGP_SETTINGS_FILE, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK)
    {
        if (f_write(fil, text, n, &bw) == FR_OK && bw == (UINT)n)
        {
            zoomSaved = zoomChoice;
            languageSaved = language;
        }
        f_close(fil);
    }
    Frens::f_free(fil);
}

static void ngp_settings_load()
{
    char text[100];
    UINT n = 0;
    FIL *fil = (FIL *)Frens::f_malloc(sizeof(FIL));
    if (f_open(fil, NGP_SETTINGS_FILE, FA_READ) == FR_OK)
    {
        f_read(fil, text, sizeof(text) - 1, &n);
        f_close(fil);
    }
    Frens::f_free(fil);
    text[n] = 0;
    // By hand: sscanf would add 20 KB of flash
    const char *p = strstr(text, "zoom=");
    if (p && (p[5] == '0' || p[5] == '1'))
        zoomChoice = p[5] - '0';
    p = strstr(text, "language=");
    if (p && (p[9] == '0' || p[9] == '1'))
        language = p[9] - '0';
    zoomSaved = zoomChoice;
    languageSaved = language;
}

#if NGP_ZOOM
#if FRENS_LCD_LINES
// Picture line g goes to the rows from lcdTop + lcdRow[g] up to the next one
static uint8_t lcdRow[NGP_HEIGHT + 1];
static int lcdTop = MARGINTOP;
#endif

// The picture of the game magnified as chosen (on), or the normal layout (off: a menu)
static void applyZoom(bool on)
{
    const bool big = on && zoomChoice;
#if FRENS_LCD_LINES
    const int num = big ? 3 : 2;
    for (int g = 0; g <= NGP_HEIGHT; g++)
        lcdRow[g] = (g * num + 1) / 2;
    lcdTop = (LCD_LINES_HEIGHT - lcdRow[NGP_HEIGHT]) / 2;
    if (big)
        lcd_lines_set_zoom(LEFTMARGIN, NGP_WIDTH, NGP_WIDTH * 3 / 2);
    lcd_lines_set_margins(lcdTop, LCD_LINES_HEIGHT - lcdTop - lcdRow[NGP_HEIGHT]);
    lcd_lines_set_view(big ? LCD_LINES_VIEW_ZOOM : LCD_LINES_VIEW_ORIGINAL);
#else
    if (!hstx_setZoom(big ? HSTX_ZOOM_3X : HSTX_ZOOM_OFF, LEFTMARGIN, MARGINTOP, NGP_WIDTH, NGP_HEIGHT))
        printf("Picture size 3x does not fit\n");
#endif
#if FRENS_LCD || FRENS_LCD_LINES
    fpsX = big ? LEFTMARGIN + 8 : FPS_X; // the part beside the picture is not sent with every frame
#else
    fpsX = big ? 4 : FPS_X;
#endif
}
#else
static inline void applyZoom(bool) {}
#endif

static const MenuEmulatorOption ngpOptions[] = {
#if NGP_ZOOM
    {"Picture size", "Normal or 3x (Select+A/B)", 2, zoomNames, ZOOM_DEFAULT, [] { return zoomChoice; },
     [](int c) { zoomChoice = c; ngp_settings_save(); }},
#endif
    {"Language", "Of the console, from the next start", 2, languageNames, 0, [] { return language; },
     [](int c) { language = c; ngp_settings_save(); }},
};

// The bezel around the picture, only with a framebuffer
static void loadoverlay()
{
#if PICO_RP2350
    if (!Frens::isFrameBufferUsed())
        return;
    const char *console = (const char *)(HSTX ? EmuOverlay_555 : EmuOverlay_444);
    if (settings.flags.borderMode == FrensSettings::NOBORDER)
    {
        Frens::clearOverLay();
        return;
    }
    if (settings.flags.borderMode == FrensSettings::DEFAULTBORDER)
    {
        Frens::loadOverLay(nullptr, console, SIDE_BEZEL);
        return;
    }
    // The bezel of this game, or the console when the card has none
    char path[48];
    char crc[9];
    snprintf(crc, sizeof(crc), "%08X", (unsigned)Frens::getCrcOfLoadedRom());
    snprintf(path, sizeof(path), "/metadata/NGP/Images/Bezels/%c/%s%s", crc[0], crc, FILEXTFORSEARCH);
    Frens::loadOverLay(path, console, SIDE_BEZEL);
#endif
}

// ---- picture -------------------------------------------------------------------------------

extern "C" uint16_t __not_in_flash_func(ngp_color)(uint16_t c) // B << 8 | G << 4 | R
{
#if HSTX
    // 4 to 5 bits: the highest bit once more at the end
    const unsigned r = c & 15, g = (c >> 4) & 15, b = (c >> 8) & 15;
    return (r << 1 | r >> 3) << 10 | (g << 1 | g >> 3) << 5 | (b << 1 | b >> 3);
#else
    return (c & 15) << 8 | (c & 0xF0) | (c >> 8 & 15);
#endif
}

static void pushAudio();

#if NGP_OWN_PICTURE
// PicoDVI on the RP2040 has no memory for a framebuffer of the whole screen, and a queue of lines
// is short: when one line comes too late, the driver shows a red frame. So during a game core1
// takes the lines from this picture of the console (Frens::setLineStreamFill). It is written like
// a ring: a line may be up to a whole frame ahead of the display. A line that is late after all
// shows what was there in the frame before.
static uint16_t *picture;             // [NGP_HEIGHT][NGP_WIDTH], only during a game
static volatile uint32_t linesShown;  // by core1, all frames together
static uint32_t linesDrawn;           // likewise by core0
#if EMU_FRAME_STATS
static uint32_t linesLate;
#endif

// Core1: line of the screen, 320 pixels. dst still holds the line before.
static void __not_in_flash_func(streamLine)(int line, uint16_t *dst)
{
    const unsigned l = line - MARGINTOP;
    if (l >= NGP_HEIGHT)
    {
        if (l == NGP_HEIGHT || line == 0)
            for (int i = 0; i < 320; i++)
                dst[i] = 0;
        return;
    }
    const uint32_t *s = (const uint32_t *)(picture + l * NGP_WIDTH);
    uint32_t *d = (uint32_t *)(dst + LEFTMARGIN);
    for (const uint32_t *end = s + NGP_WIDTH / 2; s < end; s += 4, d += 4)
    {
        const uint32_t a = s[0], b = s[1], c = s[2], e = s[3];
        d[0] = a;
        d[1] = b;
        d[2] = c;
        d[3] = e;
    }
    linesShown = linesShown + 1;
    if (settings.flags.displayFrameRate)
    {
        const unsigned row = l - FPS_LINE;
        if (row < FPS_ROWS * 8)
            drawFps(dst, row);
        else if (row == FPS_ROWS * 8)
            for (int i = 0; i < FPS_COLS * 8; i++)
                dst[fpsX + i] = 0;
    }
}

size_t pictureReserve()
{
    return picture ? 0 : NGP_WIDTH * NGP_HEIGHT * sizeof(uint16_t);
}

static void startStream()
{
    if (picture)
        return;
    picture = (uint16_t *)Frens::f_malloc(pictureReserve());
    memset(picture, 0, NGP_WIDTH * NGP_HEIGHT * sizeof(uint16_t));
    linesShown = linesDrawn = 0;
    Frens::setLineStreamFill(streamLine);
    // Core1 waits for a line in the queue. Give it one, the last of a frame, to see the change.
    Frens::Video::Line out;
    Frens::Video::lineBegin(out, SCREENHEIGHT - 1);
    memset(out.px, 0, 320 * sizeof(uint16_t));
    Frens::Video::lineEnd(out, SCREENHEIGHT - 1);
}

// Back to the queue, which the menus use
static void stopStream()
{
    if (!picture)
        return;
    Frens::setLineStreamFill(nullptr);
    while (Frens::lineStreamActive())
        tight_loop_contents();
    Frens::f_free(picture);
    picture = nullptr;
}

// The place for the next line. Waits until the display has had this line of the frame before.
static inline uint16_t *pictureLine(int line)
{
    if (line == 0 && (int32_t)(linesShown - linesDrawn) > NGP_HEIGHT)
        linesDrawn = linesShown / NGP_HEIGHT * NGP_HEIGHT; // more than a frame behind: skip
    while ((int32_t)(linesDrawn - linesShown) >= NGP_HEIGHT)
        tight_loop_contents();
#if EMU_FRAME_STATS
    linesLate += (int32_t)(linesShown - linesDrawn) > 0;
#endif
    linesDrawn++;
    return picture + line * NGP_WIDTH;
}
#else
static inline void startStream() {}
static inline void stopStream() {}
#endif

#if !FRENS_VIDEO_FB_ALWAYS && !NGP_OWN_PICTURE
// The line buffers go round. After a menu they still hold its lines: clear them whole.
static int clearLines;
#endif

extern "C" void __not_in_flash_func(ngp_line_out)(int line, const uint8_t *pix, const uint16_t *colors)
{
#if EMU_FRAME_STATS
    const uint32_t t0 = Frens::time_us();
#endif
#if NGP_OWN_PICTURE
    uint16_t *d = pictureLine(line);
#else
    Frens::Video::Line out;
    Frens::Video::lineBegin(out, line + MARGINTOP);
    uint16_t *px = out.px;
    uint16_t *d = px + LEFTMARGIN;
#endif
#if EMU_FRAME_STATS
    waitUs += Frens::time_us() - t0;
#endif
#if !FRENS_VIDEO_FB_ALWAYS && !NGP_OWN_PICTURE
    if (!Frens::Video::fbActive())
    {
#if FRENS_LCD_LINES
        // Eight buffers, shared with the menus
        __builtin_memset(px, 0, LEFTMARGIN * sizeof(uint16_t));
        __builtin_memset(px + LEFTMARGIN + NGP_WIDTH, 0, LEFTMARGIN * sizeof(uint16_t));
#else
        if (clearLines)
        {
            clearLines--;
            __builtin_memset(px, 0, 320 * sizeof(uint16_t));
        }
        else if (settings.flags.displayFrameRate)
            __builtin_memset(px + FPS_X, 0, FPS_COLS * 8 * sizeof(uint16_t));
#endif
    }
#endif
    for (const uint8_t *end = pix + NGP_WIDTH; pix < end; pix += 4, d += 4)
    {
        const uint16_t a = colors[pix[0]], b = colors[pix[1]], e = colors[pix[2]], f = colors[pix[3]];
        d[0] = a;
        d[1] = b;
        d[2] = e;
        d[3] = f;
    }
#if !NGP_OWN_PICTURE
    if (settings.flags.displayFrameRate && (unsigned)(line - FPS_LINE) < FPS_ROWS * 8)
        drawFps(px, line - FPS_LINE);
#endif

#if NGP_OWN_PICTURE
    // core1 comes for it
#elif FRENS_LCD_LINES
    const int last = lcdTop + lcdRow[line + 1] - 1;
    for (int r = lcdTop + lcdRow[line]; r < last; r++)
    {
        Frens::Video::Line copy;
        Frens::Video::lineBegin(copy, r);
        __builtin_memcpy(copy.px, px, LCD_LINES_WIDTH * sizeof(uint16_t));
        Frens::Video::lineEnd(copy, r);
    }
    Frens::Video::lineEnd(out, last);
#else
    Frens::Video::lineEnd(out, line + MARGINTOP);
#endif
    if ((line & 15) == 15)
        pushAudio(); // in pieces: the queues are not much longer than the sound of a frame
}

// ---- sound ---------------------------------------------------------------------------------
//
// The outputs take 44100 samples per second, 735 per frame of the display. Before each frame
// the core is asked for a few more or less than that, so that the queue of the output stays at
// the same level: it never runs empty or full, whatever the exact speed of either side.
//
// The targets: with a framebuffer a whole frame, 735 samples, comes within a few ms and must
// still fit in the queue; for I2S that takes one of 2048 (CMakeLists.txt). Without one the sound
// comes at the speed of the display, except during the vertical blank, which may take 5 ms
// (220 samples).

static inline bool useExternalAudio()
{
#if EXT_AUDIO_IS_ENABLED
    return settings.flags.useExtAudio == 1 || Frens::isHeadPhoneJackConnected();
#else
    return false;
#endif
}

static int audioSamplesWanted()
{
    int level, target;
#if EXT_AUDIO_IS_ENABLED
#ifndef I2S_AUDIO_RING_SIZE
#define I2S_AUDIO_RING_SIZE 1024
#endif
    if (useExternalAudio())
    {
        level = I2S_AUDIO_RING_SIZE - 1 - EXT_AUDIO_GET_FREE();
        // The DMA takes 128 samples at a time and stops when it finds less
        target = 512;
    }
    else
#endif
    {
#if FRENS_LCD_LINES
        level = lcd_lines_audio_level();
        target = lcd_lines_audio_target();
#elif FRENS_LCD && PWM_AUDIO_IS_ENABLED
        level = pwm_audio_queued_frames();
        target = PWM_AUDIO_TARGET_FRAMES;
#elif HSTX
        level = (int)hstx_di_queue_get_level() * 4;
        target = 40 * 4;
#else
        auto &ring = dvi_->getAudioRingBuffer();
        level = (int)ring.getBufferSize() - (int)ring.getFullWritableSize() - 1;
        target = (int)ring.getBufferSize() / (NGP_OWN_PICTURE ? 2 : 3);
#endif
    }
    return 735 + std::clamp((target - level) / 32, -8, 8);
}

// Takes out a constant level, which a game may leave on the two DACs
struct DcBlock
{
    int32_t last = 0, y = 0;
    inline __attribute__((always_inline)) int operator()(int x)
    {
        y += x - last - (y >> 9);
        last = x;
        return std::clamp<int32_t>(y, -32768, 32767);
    }
};
static DcBlock dcLeft, dcRight;

// Sends what the core has made since the last time
static void __not_in_flash_func(pushAudio)()
{
    const int16_t *s;
    const int n = ngp_audio(&s);
#if EXT_AUDIO_IS_ENABLED
    if (useExternalAudio())
    {
        for (int i = 0; i < n; i++, s += 2)
        {
            // half: a DAC feeds an amplifier or headphones directly
            const int l = dcLeft(s[0]) >> 1, r = dcRight(s[1]) >> 1;
            EXT_AUDIO_ENQUEUE_SAMPLE(l, r);
#if ENABLE_VU_METER
            if (settings.flags.enableVUMeter)
                addSampleToVUMeter(l);
#endif
        }
        return;
    }
#endif
    Frens::Video::audioWrite(n, [&](int &l, int &r) __attribute__((always_inline))
    {
        l = dcLeft(s[0]);
        r = dcRight(s[1]);
        s += 2;
#if ENABLE_VU_METER
        if (settings.flags.enableVUMeter)
            addSampleToVUMeter(l);
#endif
    });
}

// ---- clock of the console ------------------------------------------------------------------

extern "C" void ngp_get_time(uint8_t t[7])
{
    struct tm now;
    // Without a clock chip: the time since power on, from the first of January 2000
    frens_rtc_to_tm(frens_rtc_valid() ? frens_rtc_now() : (time_t)(946684800u + time_us_64() / 1000000), &now);
    t[0] = now.tm_year % 100;
    t[1] = now.tm_mon + 1;
    t[2] = now.tm_mday;
    t[3] = now.tm_hour;
    t[4] = now.tm_min;
    t[5] = now.tm_sec;
    t[6] = now.tm_wday;
}

// ---- controllers ---------------------------------------------------------------------------

// As nespad_read_finish() and wiipad_read() deliver them
enum : int
{
    A = 1 << 0,
    B = 1 << 1,
    SELECT = 1 << 2,
    START = 1 << 3,
    UP = 1 << 4,
    DOWN = 1 << 5,
    LEFT = 1 << 6,
    RIGHT = 1 << 7
};

static void hotkeys(int held, int pushed)
{
    if (held & SELECT)
    {
        if (pushed & START)
        {
            showSettings = true;
        }
        else if (pushed & (UP | DOWN))
        {
#if !HSTX
            Frens::screenMode(pushed & UP ? -1 : +1);
            applyZoom(true); // on the LCD the screen mode sets the view
#else
            Frens::toggleScanLines();
#endif
        }
#if EXT_AUDIO_IS_ENABLED && !HSTX && !FRENS_LCD_LINES
        else if (pushed & LEFT)
        {
            settings.flags.useExtAudio = !settings.flags.useExtAudio;
        }
#endif
#if ENABLE_VU_METER
        else if (pushed & RIGHT)
        {
            settings.flags.enableVUMeter = !settings.flags.enableVUMeter;
            turnOffAllLeds();
        }
#endif
#if NGP_ZOOM
        else if (pushed & (A | B))
        {
            zoomChoice = !zoomChoice;
            applyZoom(true);
            loadoverlay(); // the frame rate moves, and the bezel depends on the size
        }
#endif
    }
    else if (held & START)
    {
        if (pushed & A)
        {
            settings.flags.displayFrameRate = !settings.flags.displayFrameRate;
            loadoverlay(); // without the digits
#if !FRENS_VIDEO_FB_ALWAYS && !NGP_OWN_PICTURE
            clearLines = 2 * NGP_HEIGHT;
#endif
        }
        else if (pushed & (UP | DOWN))
        {
            loadSaveStateMenu = true;
            quickSaveAction = pushed & UP ? SaveStateTypes::LOAD : SaveStateTypes::SAVE;
        }
#if FRENS_VOLUME_CONTROL
        else if (pushed & (LEFT | RIGHT))
        {
            settings.volumeLevel = std::clamp<int>(settings.volumeLevel + (pushed & RIGHT ? 1 : -1),
                                                   FRENS_VOLUME_MIN, FRENS_VOLUME_MAX);
            Frens::setVolume(settings.volumeLevel);
        }
#endif
    }
}

// All controllers together are the one player's. Sets gameButtons.
static void readControllers()
{
    static int previous;

    // v: by name, for the button combinations. g: what the game sees. They differ
    // with Button Layout = SNES: on a pad with four face buttons A and B of the console are the
    // bottom and left button (SNES B and Y) then.
    int v = 0, g = 0;
    const bool snesLayout = settings.flags.snesButtonLayout;
    for (int i = 0; i < 2; i++)
    {
        using Button = io::GamePadState::Button;
        auto &gp = io::getCurrentGamePadState(i);
        auto convert = [](uint32_t b) {
            return (b & Button::LEFT ? LEFT : 0) | (b & Button::RIGHT ? RIGHT : 0) | (b & Button::UP ? UP : 0) |
                   (b & Button::DOWN ? DOWN : 0) | (b & Button::A ? A : 0) | (b & Button::B ? B : 0) |
                   (b & Button::SELECT ? SELECT : 0) | (b & Button::START ? START : 0);
        };
        // the buttons of a handheld (FRENS_GPIO_GAMEPAD, else none)
        const int local = i == 0 ? convert(io::readGpioGamePad()) : 0;
        const int pad = convert(gp.buttons);
        v |= pad | local;
        g |= local;
        if (snesLayout && gp.snesFaceButtons)
            g |= (pad & ~(A | B)) | (gp.buttons & Button::B ? A : 0) | (gp.buttons & Button::Y ? B : 0);
        else
            g |= pad;
#if NES_PIN_CLK != -1
        // The bits of both are those of the enum above
        v |= nespad_states[i];
        // A NES pad shifts out A and B; a SNES pad its B and Y in their place, which is the
        // SNES layout. In the NES layout its A and B count by name.
        if (snesLayout || nespad_padtype[i] != NESPAD_TYPE_SNES)
        {
            g |= nespad_states[i];
        }
        else
        {
            const uint16_t ext = nespad_states_ext[i];
            g |= (ext & 0xFF & ~(A | B)) | (ext & (1u << 8) ? A : 0) | (ext & (1u << 0) ? B : 0);
        }
#endif
    }
#if WII_PIN_SDA >= 0 and WII_PIN_SCL >= 0
    v |= wiipad_raw_cached & 0xFF;
    // wiipad_read() has b (bottom) in bit 1 and y (left) in bit 9
    g |= !snesLayout ? wiipad_raw_cached & 0xFF
                     : (wiipad_raw_cached & 0xFF & ~(A | B)) | (wiipad_raw_cached & B ? A : 0) |
                           (wiipad_raw_cached & (1 << 9) ? B : 0);
#endif
    const int pushed = v & ~previous;
    previous = v;
    hotkeys(v, pushed);
    // SELECT is not on the console. A combination with it is not for the game.
    // The console has A on the left and B on the right, the other way round than the pads.
    gameButtons = v & SELECT ? 0
                             : (g & UP ? NGP_UP : 0) | (g & DOWN ? NGP_DOWN : 0) | (g & LEFT ? NGP_LEFT : 0) |
                                   (g & RIGHT ? NGP_RIGHT : 0) | (g & B ? NGP_A : 0) | (g & A ? NGP_B : 0) |
                                   (g & START ? NGP_OPTION : 0);
}

// ---- frames --------------------------------------------------------------------------------

// Back in the game after a menu
static void backInGame(bool start = false)
{
#if FRENS_VIDEO_FB_ALWAYS
    if (start)
        memset(Frens::Video::fbBase(), 0, SCREENWIDTH * SCREENHEIGHT * sizeof(uint16_t)); // the last of the menu
#endif
    if (!reset)
        applyZoom(true); // before the bezel, so that it does not show at another size first
    loadoverlay();
#if !FRENS_VIDEO_FB_ALWAYS && !NGP_OWN_PICTURE
    clearLines = 2 * NGP_HEIGHT;
#endif
    if (!reset)
        startStream();
}

int ProcessAfterFrameIsRendered(bool frommenu)
{
#if NES_PIN_CLK != -1
    nespad_read_start();
#endif
    auto count = Frens::Video::frameCount();
    auto onOff = hw_divider_s32_quotient_inlined(count, 60) & 1;
    Frens::blinkLed(onOff);
#if NES_PIN_CLK != -1
    nespad_read_finish(); // sets nespad_states
#endif
    tuh_task();
    if (settings.flags.displayFrameRate)
    {
        // 1-second windowed average, as pico-pcePlus does. A per-frame value jitters by one around
        // 60 where frames are paced by lines rather than by a vsync (the RP2040 LCDs), and on the
        // Pico-Eval-Board, which shows the even rows of one frame and the odd rows of the next, the
        // two values then mix into an unreadable digit.
        static uint32_t fpsFrames = 0;
        fpsFrames++;
        const uint32_t elapsed_us = Frens::time_us() - start_tick_us;
        if (elapsed_us >= 1000000)
        {
            fps = (uint32_t)((fpsFrames * 1000000ull + elapsed_us / 2) / elapsed_us);
            if (fps > 99)
                fps = 99; // two digits
            fpsFrames = 0;
            start_tick_us = Frens::time_us();
            fpsString[0][0] = '0' + (fps / 10);
            fpsString[0][1] = '0' + (fps % 10);
#if EMU_FRAME_STATS
            msText(fpsString[1], statFrames ? statSum / statFrames : 0);
            msText(fpsString[2], statMax);
            uint32_t red = 0; // lines the display had to show without a picture
#if !HSTX && !FRENS_LCD && !FRENS_LCD_LINES
            static uint32_t missed;
            red = dvi_->getMissedLines() - missed;
            missed += red;
#endif
#if NGP_OWN_PICTURE
            const unsigned long late = linesLate;
            linesLate = 0;
#else
            const unsigned long late = 0;
#endif
            snprintf(statText, sizeof(statText), "%lu fps, emulation %lu us average, %lu longest, between %lu, red %lu, late %lu\r\n",
                     (unsigned long)fps, (unsigned long)(statFrames ? statSum / statFrames : 0),
                     (unsigned long)statMax, (unsigned long)restMax, (unsigned long)red, late);
            statPos = 0;
            statSum = statMax = statFrames = restMax = 0;
#endif
        }
    }
#if WII_PIN_SDA >= 0 and WII_PIN_SCL >= 0
    wiipad_raw_cached = wiipad_read();
#endif
#if ENABLE_VU_METER
    if (isVUMeterToggleButtonPressed())
    {
        settings.flags.enableVUMeter = !settings.flags.enableVUMeter;
        turnOffAllLeds();
    }
#endif
    if (showSettings)
    {
        showSettings = false;
#if NGP_OWN_PICTURE
        // The picture of the game stays until the menu takes over, see menuShow() in pico_shared.
        // Without the memory for both there is a short black picture in between.
        if (!menuFitsBesidePicture())
            stopStream();
#endif
        applyZoom(false); // the menu draws at the normal layout
        ngp_settings_save();
        saveCartridge(romName);
        FrensSettings::savesettings();
        const int rval = showSettingsMenu(true);
        if (rval == 3)
        {
            reset = true;
            if (isAutoSaveStateConfigured())
            {
                loadSaveStateMenu = true;
                quickSaveAction = SaveStateTypes::SAVE_AND_EXIT;
            }
        }
        else if (rval == 4)
        {
            loadSaveStateMenu = true;
            quickSaveAction = SaveStateTypes::NONE;
        }
        else if (rval == 5)
        {
            reset = resetGame = true;
        }
        if (!loadSaveStateMenu)
            backInGame();
    }
    if (loadSaveStateMenu)
    {
        // A state that starts with the game waits until the game has run for a moment
        if (quickSaveAction == SaveStateTypes::LOAD_AND_START && framesBeforeAutoState > 0)
        {
            framesBeforeAutoState--;
        }
        else
        {
            char msg[24];
            snprintf(msg, sizeof(msg), "CRC %08X", (unsigned)Frens::getCrcOfLoadedRom());
            stopStream();
            applyZoom(false);
            if (!showSaveStateMenu(Emulator_SaveState, Emulator_LoadState, msg, quickSaveAction))
                reset = true;
            loadSaveStateMenu = false;
            backInGame();
        }
    }
    return count;
}

static void __not_in_flash_func(process)()
{
    backInGame(true);
    while (!reset)
    {
        Frens::PaceFrames60fps(false);
        Frens::pollHeadPhoneJack();
        readControllers();
        ngp_set_frame_samples(audioSamplesWanted());
#if EMU_FRAME_STATS
        waitUs = 0;
        const uint32_t t0 = Frens::time_us();
        restMax = std::max(restMax, t0 - frameEnd);
#endif
        ngp_run_frame(gameButtons, true);
        pushAudio();
#if EMU_FRAME_STATS
        frameEnd = Frens::time_us();
        const uint32_t us = frameEnd - t0 - waitUs;
        statSum += us;
        statMax = std::max(statMax, us);
        statFrames++;
        sendStats();
#endif
        ProcessAfterFrameIsRendered(false);
    }
    stopStream();
    applyZoom(false); // the rom browser draws at the normal layout
    ngp_settings_save();
    saveCartridge(romName);
}

int main()
{
    static char selectedRom[FF_MAX_LFN];
    romName = selectedRom;
    ErrorMessage[0] = selectedRom[0] = 0;

    Frens::setClocksAndStartStdio(CPUFreqKHz, VREG_VOLTAGE_1_20);

    printf("==========================================================================================\n");
    printf("Pico-NGP+ %s\n", SWVERSION);
    printf("Build date: %s\n", __DATE__);
    printf("Build time: %s\n", __TIME__);
    printf("CPU freq: %d kHz\n", clock_get_hz(clk_sys) / 1000);
    printf("Stack size: %d bytes\n", PICO_STACK_SIZE);
    printf("==========================================================================================\n");
    printf("Starting up...\n");
    FrensSettings::initSettings(FrensSettings::emulators::NGP);
    isFatalError = !Frens::initAll(selectedRom, CPUFreqKHz, MARGINTOP, MARGINBOTTOM, 1024, false, true);
#if HSTX
    pico_hdmi_set_audio_sample_rate(SAMPLE_RATE);
#endif
    // Two of the four screen modes make pixels 8:7 wide, which is not for this console
    if (settings.screenMode != ScreenMode::NOSCANLINE_1_1 && settings.screenMode != ScreenMode::SCANLINE_1_1)
    {
        settings.screenMode = ScreenMode::NOSCANLINE_1_1;
        FrensSettings::savesettings();
    }
    g_settings_visibility = g_settings_visibility_ngp;
    g_available_screen_modes = g_available_screen_modes_ngp;
    scaleMode8_7_ = Frens::applyScreenMode(settings.screenMode);
    ngp_settings_load();
    menuSetEmulatorOptions(ngpOptions, sizeof(ngpOptions) / sizeof(ngpOptions[0]));

    bool showSplash = true;
    while (true)
    {
        if (strlen(selectedRom) == 0 || reset)
        {
            // Free the previous game before the menu lists the directory: the list leaves out games that
            // do not fit in the free PSRAM, which would be the 4 MB game that was just played.
            // Without PSRAM this is an address in flash.
            if (Frens::isPsramEnabled())
            {
                Frens::f_free((void *)ROM_FILE_ADDR);
                ROM_FILE_ADDR = 0;
            }
            // Returns with PSRAM only. Without, the Pico restarts with the game in flash.
            menu("Pico-NGP+", ErrorMessage, isFatalError, showSplash, ".ngp .ngc", selectedRom);
        }
        reset = false;
        FILINFO *info = (FILINFO *)Frens::f_malloc(sizeof(FILINFO));
        const FRESULT fr = f_stat(selectedRom, info);
        const uint32_t size = fr == FR_OK ? info->fsize : 0;
        Frens::f_free(info);
        printf("Now playing: %s (%lu bytes)\n", selectedRom, (unsigned long)size);

        if (isAutoSaveStateConfigured())
        {
            char path[40];
            getAutoSaveStatePath(path, sizeof(path));
            if (Frens::fileExists(path))
            {
                loadSaveStateMenu = true;
                quickSaveAction = SaveStateTypes::LOAD_AND_START;
                framesBeforeAutoState = 120;
            }
        }
        do
        {
            reset = resetGame = false;
            Frens::setVolume(settings.volumeLevel);
            ngp_set_language(language == 0);
            if (!ngp_init(reinterpret_cast<const uint8_t *>(ROM_FILE_ADDR), size, SAMPLE_RATE))
            {
                snprintf(ErrorMessage, ERRORMESSAGESIZE, "Not a Neo Geo Pocket game");
                printf("%s\n", ErrorMessage);
                break;
            }
            loadCartridgeSave(selectedRom);
            if (showSplash && !Frens::isPsramEnabled())
            {
                // After the restart the monitor needs time to show a picture again
                showSplash = false;
#if NGP_OWN_PICTURE
                startStream();
                while (linesShown < 180 * NGP_HEIGHT)
                    tuh_task();
#else
                menuPumpBlankFrames(180);
#endif
            }
            Frens::PaceFrames60fps(true);
            process();
            freeCartridgePages();
        } while (resetGame);
        selectedRom[0] = 0;
        showSplash = false;
#if ENABLE_VU_METER
        turnOffAllLeds();
#endif
    }
    return 0;
}
