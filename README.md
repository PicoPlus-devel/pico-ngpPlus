# pico-ngpPlus

A Neo Geo Pocket and Neo Geo Pocket Color emulator for the Raspberry Pi Pico (RP2040) and Pico 2 (RP2350). Games are read from an SD card and shown over HDMI or on an LCD, depending on the board.

The project is in development and has not been released.

## Status

| Board | HW_CONFIG | State |
|---|---|---|
| Pimoroni Pico DV Demo Base with a Pico (RP2040) | 1 | Tested on the board |
| Adafruit Fruit Jam (RP2350) | 8 | Tested on the board, some tests remain |
| Breadboard or PCB with a Pico or Pico 2 | 2 | Builds, not tested |
| Adafruit Fruit Jam with Touch Deck LCD | 19 | Builds, not tested |
| PicoPocket with a Pico or Pico 2 | 20 | Builds, not tested |

The other boards of the pico_shared framework are listed in `buildAll.sh`, but have not been built yet.

On a board without PSRAM a game is written to the flash memory before it starts. A Pico with 2 MB of flash can hold games of up to about 1.4 MB. On a board with PSRAM games are loaded into PSRAM.

## Use

Put the games (`.ngp`, `.ngc`) on an SD card formatted as FAT32 or exFAT, for example in `/roms/NGP`. A BIOS file is not needed. Games and saves are not part of this repository.

Cartridge saves are kept in `/SAVES`, save states in `/SAVESTATES`.

| Buttons in a game | Function |
|---|---|
| START | Option button of the console |
| SELECT + START | Settings menu |
| SELECT + UP / DOWN | Scanlines or screen mode, depending on the board |
| SELECT + A / B | Picture size: Normal or 3x (RP2350 boards with HSTX video and LCD boards) |
| START + UP / DOWN | Load / save a state |
| START + LEFT / RIGHT | Volume, on boards with volume control |
| START + A | Frame rate on or off |

In the game list, START shows the box art and the description of a game, when the metadata is installed.

## Metadata and bezels

The metadata consists of box art, a description and a bezel for each game. It is stored on the SD card in `/Metadata/NGP`. The files are named after the CRC32 of the game.

On RP2350 boards with HDMI, the bezel is shown around the picture at the Normal size. **Border Mode** in the settings menu selects the bezel of the game or a drawing of the console. A game without its own bezel shows the console.

`tools/mkmetadata.py` makes the metadata from the sources listed under Credits. The downloaded pictures are not part of this repository. For the game information it needs the Client ID and secret of an [IGDB](https://api-docs.igdb.com/) account, which are passed as environment variables.

## Building

The Pico SDK and the ARM toolchain are required, and Pico-PIO-USB for boards that use it.

```sh
git clone --recurse-submodules https://github.com/PicoPlus-devel/pico-ngpPlus.git
cd pico-ngpPlus
git -C pico_shared apply ../patches/pico_shared.patch
./bld.sh -c 1        # Pimoroni Pico DV Demo Base, RP2040
./bld.sh -c 8 -2     # Fruit Jam, RP2350
./bld.sh -h          # all options and boards
```

The patch adds the Neo Geo Pocket to the shared framework. It is needed until these changes are part of pico_shared.

`hosttest/` contains a program that runs the emulator core on a PC, see [hosttest/README.md](hosttest/README.md).

## Credits

- pico-ngpPlus, and the [pico_shared](https://github.com/PicoPlus-devel/pico_shared) framework it is built on: [Frank Hoedemakers](https://github.com/fhoedemakers).
- TLCS-900/H CPU core: [RACE](https://github.com/libretro/RACE), by Judge_, Flavor, Thor and others.
- Memory map, start values, replacement for the BIOS and its font: NeoPop, by neopop_uk, and [Beetle NGP](https://github.com/libretro/beetle-ngp-libretro), by the Mednafen team and libretro. Beetle NGP was also used as the reference for tests.
- Bus clock and timer behaviour: [ares](https://github.com/ares-emulator/ares), by Near and the ares team.
- Sound chip: written after the descriptions in Beetle NGP (T6W28_Apu by Blargg) and ares.
- Z80 CPU core: MAME, by Juergen Buchmueller, in the version of SMS Plus by Charles MacDonald.
- DVI output on boards without HSTX: [PicoDVI](https://github.com/Wren6991/PicoDVI), by Luke Wren, and the version with sound by [shuichitakano](https://github.com/shuichitakano/pico_lib).
- HSTX video driver and I2S audio in pico_shared: [fliperama86](https://github.com/fliperama86) and Frank Hoedemakers.
- Metadata: names and checksums from [No-Intro](https://no-intro.org/) by way of [libretro-database](https://github.com/libretro/libretro-database), box art and logos from [libretro-thumbnails](https://github.com/libretro-thumbnails), descriptions and additional artwork from [IGDB](https://www.igdb.com/).

Neo Geo Pocket and Neo Geo Pocket Color are trademarks of SNK. This project is not affiliated with SNK.

## License

The project is available under the GNU General Public License version 3, see [LICENSE](LICENSE). The Z80 core in `ngp/z80` has its own terms, which do not allow commercial use without the permission of its author. They are stated in `ngp/z80/z80.c`.

### Use of AI

The changes to the emulation core, the video and sound, the board glue, the drawings, the metadata tools, the host program and the documentation were developed by Frank Hoedemakers with the help of [Anthropic Claude](https://www.anthropic.com/claude) (Opus 5.6).
