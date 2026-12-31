// Files of a running game: save states and what the game wrote into its cartridge.
#include <malloc.h>
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "FrensHelpers.h"
#include "ff.h"
#include "ngp/ngp.h"
#include "state.h"

// The core reads and writes through callbacks, one file at a time.
static FIL *file;

static bool put(const void *data, uint32_t len)
{
    UINT n;
    return f_write(file, data, len, &n) == FR_OK && n == len;
}

static bool get(void *data, uint32_t len)
{
    UINT n;
    return f_read(file, data, len, &n) == FR_OK && n == len;
}

// Opens path and runs work() on it. The FIL (over 500 bytes) is not on the small stack.
static bool withFile(const char *path, BYTE mode, bool (*work)())
{
    file = (FIL *)Frens::f_malloc(sizeof(FIL));
    FRESULT fr = f_open(file, path, mode);
    bool ok = fr == FR_OK;
    if (ok)
    {
        ok = work();
        fr = f_close(file);
        ok = ok && fr == FR_OK;
    }
    if (!ok)
        printf("Cannot %s %s (%d)\n", mode == FA_READ ? "read" : "write", path, fr);
    Frens::f_free(file);
    file = nullptr;
    return ok;
}

int Emulator_SaveState(const char *path)
{
    return withFile(path, FA_WRITE | FA_CREATE_ALWAYS, [] { return ngp_state_save(put); }) ? 0 : -1;
}

int Emulator_LoadState(const char *path)
{
    return withFile(path, FA_READ, [] { return ngp_state_load(get); }) ? 0 : -1;
}

// ---- cartridge -----------------------------------------------------------------------------

static void savePath(char *path, size_t size, const char *rom)
{
    const char *name = strrchr(rom, '/');
    name = name ? name + 1 : rom;
    const char *dot = strrchr(name, '.');
    int len = dot ? (int)(dot - name) : (int)strlen(name);
    snprintf(path, size, "%s/%.*s.ngf", GAMESAVEDIR, len, name);
}

void loadCartridgeSave(const char *rom)
{
    char *path = (char *)Frens::f_malloc(FF_MAX_LFN + 1);
    savePath(path, FF_MAX_LFN + 1, rom);
    if (Frens::fileExists(path))
    {
        const bool ok = withFile(path, FA_READ, [] { return ngp_flash_load(get); });
        printf("Cartridge save %s: %s, %lu pages\n", path, ok ? "loaded" : "not usable",
               (unsigned long)ngp_flash_stats.pages);
    }
    Frens::f_free(path);
}

void saveCartridge(const char *rom)
{
    if (!ngp_flash_dirty)
        return;
    char *path = (char *)Frens::f_malloc(FF_MAX_LFN + 1);
    savePath(path, FF_MAX_LFN + 1, rom);
    if (withFile(path, FA_WRITE | FA_CREATE_ALWAYS, [] { return ngp_flash_save(put); }))
    {
        ngp_flash_dirty = false;
        printf("Cartridge saved in %s, %lu pages, %lu bytes lost\n", path,
               (unsigned long)ngp_flash_stats.pages, (unsigned long)ngp_flash_stats.lost);
    }
    Frens::f_free(path);
}

// Every block has the address of the one before it in front.
static uint32_t *blocks;
#if NGP_OWN_PICTURE
#define KEEP_FREE (8 * 1024 + pictureReserve()) // the menus get the memory of the picture
#else
#define KEEP_FREE (40 * 1024) // for the menu, whose screen saver loads a picture of 34 KB
#endif

// What malloc() can surely still give in one piece: the end of the heap
static size_t heapLeft()
{
    extern char __StackLimit;
    extern char end;
    struct mallinfo mi = mallinfo();
    return (size_t)(&__StackLimit - &end) - mi.arena + mi.keepcost;
}

#if NGP_OWN_PICTURE
// The settings menu needs about 10 KB
bool menuFitsBesidePicture()
{
    return heapLeft() >= 16 * 1024;
}
#endif

extern "C" void *ngp_flash_alloc(size_t size)
{
    size += sizeof(uint32_t);
    // f_malloc() stops the program when nothing is left, so look first
    const size_t left = Frens::isPsramEnabled() ? Frens::GetAvailableMemory() : heapLeft();
    if (left < size + KEEP_FREE)
    {
        printf("No memory for the cartridge save: %u bytes left\n", (unsigned)left);
        return nullptr;
    }
    uint32_t *p = (uint32_t *)Frens::f_malloc(size);
    *p = (uint32_t)blocks;
    blocks = p;
    return p + 1;
}

void freeCartridgePages()
{
    while (blocks)
    {
        uint32_t *next = (uint32_t *)*blocks;
        Frens::f_free(blocks);
        blocks = next;
    }
}
