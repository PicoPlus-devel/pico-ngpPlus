/* What the Z80 core of SMS Plus needs from its surroundings */
#ifndef NGP_Z80_SHARED_H
#define NGP_Z80_SHARED_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "../ngp_int.h"

#define in_ram NGP_RAMFUNC

/* 4 KB of RAM, which is also at 0x7000 of the main CPU */
int ngp_z80_read(unsigned a);
#define NGP_ZRAM (ngp_ram + 0x3000)

#endif
