# hosttest: the Neo Geo Pocket core on a PC

Runs the unmodified core in `ngp/` on Linux, without a display. It is meant for work on
the core itself: the CPU, the picture, the sound and the cartridge saves. Display output,
SD card, PSRAM and audio hardware still have to be tested on a board.

## Build

```sh
hosttest/build.sh          # hosttest/ngp_host: AddressSanitizer and UndefinedBehaviorSanitizer
hosttest/build.sh fast     # hosttest/ngp_host_fast: optimised, for long runs
TRACE=1 hosttest/build.sh  # also logs undefined instructions, odd jumps and system calls
```

Only a C compiler is needed. No BIOS file is used.

## Run

```sh
hosttest/ngp_host [options] <rom> <frames>
```

| Option | Meaning |
|---|---|
| `-d N` | write every Nth frame as a `.ppm` file |
| `-o dir` | directory for these files, default `hosttest/out` |
| `-r file` | write the frames as raw RGB565, 160x152 |
| `-e N` | with `-r`: only every Nth frame |
| `-i script` | input, for example `A:300-310,O:500` (U D L R A B, O = Option) |
| `-z seed` | random input; the same seed gives the same run |
| `-w file` | write the sound as a `.wav` file |
| `-s file` | cartridge save (`.ngf`): read at the start, written at the end |
| `-j` | Japanese console; the default is English |
| `-t frame` | save a state after this frame, load it at the end, run the rest again and compare |
| `-m bytes` | limit the memory for changed cartridge pages, as on a board without PSRAM |

Example:

```sh
hosttest/ngp_host -d 60 -i "O:300-306,A:420-426" game.ngc 1200
python3 hosttest/ppm2png.py hosttest/out/frame_01200.ppm
```

The clock is fixed, so that a run with the same input always gives the same result.

At the end the program prints the time per frame, the sound level and what the game wrote to
its cartridge. With `-s` it also starts a new console, loads the file that was just written
and compares the whole cartridge. The exit code is 1 when there is a difference.
