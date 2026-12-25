/*
 * Save states: everything between two frames, and the changed parts of the
 * cartridge in the .ngf format. See ngp.h for the license.
 */
#include "ngp_int.h"
#include "z80/z80.h"

typedef struct {
    char id[4];
    uint32_t version;
    uint32_t rom_size;
    uint32_t rom_id;                /* start address and catalog number of the game */
    uint32_t size;                  /* of the parts below, differs between platforms */
} head_t;

static head_t make_head(void)
{
    head_t h = { { 'N', 'G', 'P', 'S' }, 1, ngp_rom_size, 0, 0 };

    h.rom_id = ngp_rom[0x1C] | ngp_rom[0x1D] << 8 | ngp_rom[0x20] << 16 | (uint32_t)ngp_rom[0x21] << 24;
    h.size = sizeof ngp + sizeof ngp_ram + sizeof ngp_cpu + z80_get_context(NULL);
    return h;
}

/* The parts that are the same for reading and writing */
static bool parts(ngp_io_t io, bool load)
{
    cpu_t *c = &ngp_cpu;

    return io(&ngp, sizeof ngp) && io(ngp_ram, sizeof ngp_ram)
        && io(&c->sr, sizeof c->sr) && io(&c->icount, sizeof c->icount)
        && io(&c->f2, sizeof c->f2) && io(&c->shift, sizeof c->shift)
        && io(&c->halted, sizeof c->halted) && io(c->r, sizeof c->r)
        && io(c->cr, sizeof c->cr) && ngp_gfx_state(io) && ngp_snd_state(io, load)
        && ngp_flash_state(io);
}

bool ngp_state_save(bool (*put)(const void *data, uint32_t len))
{
    head_t h = make_head();
    uint32_t pc = (uint32_t)((uintptr_t)ngp_cpu.pc - ngp_cpu.pcdelta) & 0xFFFFFF;

    /* nothing is changed through the pointer when writing */
    return put(&h, sizeof h) && put(&pc, sizeof pc) && parts((ngp_io_t)(void *)put, false)
        && ngp_flash_save(put);
}

bool ngp_state_load(bool (*get)(void *data, uint32_t len))
{
    head_t h, want = make_head();
    uint32_t pc;

    if (!get(&h, sizeof h) || memcmp(&h, &want, sizeof h))
        return false;                       /* another game or version: nothing changed */
    ngp_flash_clear();
    if (!get(&pc, sizeof pc) || !parts(get, true) || !ngp_flash_load(get)) {
        ngp_flash_clear();
        ngp_reset();
        return false;
    }
    ngp_cpu_banks(&ngp_cpu);
    ngp_cpu_setpc(&ngp_cpu, pc);
    ngp_cpu.loop_pc = NULL;
    ngp_flash_dirty = true;                 /* the cartridge may differ from its file */
    return true;
}
