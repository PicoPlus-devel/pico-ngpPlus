# CHANGELOG

**v1.0** is the first release: a Neo Geo Pocket and Neo Geo Pocket Color emulator for the Raspberry Pi Pico and Pico 2, with HDMI output or an LCD screen.

# General Info

[Binaries for each configuration and PCB design are at the end of this page](#downloads___).

[See the setup section in the pico-infonesPlus readme for how to install and wire up](https://github.com/PicoPlus-devel/pico-infonesPlus#setup)

# v1.0 Release notes

![The graphical menu: list of games, game information, settings during a game and splash screen](https://github.com/PicoPlus-devel/pico-ngpPlus/raw/main/assets/screenshots/menu.png)

- **Games.** Plays Neo Geo Pocket (`.ngp`) and Neo Geo Pocket Color (`.ngc`) games from the SD card. A BIOS file is not needed. Games are not included.
- **Pico and Pico 2.** Runs on boards with an RP2040 or an RP2350. On a board without PSRAM the game has to fit in the flash memory: a Pico with 2 MB of flash holds games of up to 1 MB, a Pico 2 with 4 MB games of up to 2 MB.
- **Saves.** Games save to the SD card as they do to their own cartridge. In addition, the state of a game can be saved and loaded at any moment.
- **Picture size.** Normal or 3x, on RP2350 boards with HSTX video and on LCD screens.
- **Bezels, box art and game info.** With the metadata pack on the SD card, the menu shows the box art and a description of each game. On RP2350 boards each game also has its own bezel. *Border Mode* in the settings menu switches to a drawing of the console, or turns the bezel off.
- **Graphical menu.** On RP2350 boards the menu shows the box art and details of the selected game beside the list. Without the metadata pack, a QR code leads to its download. The settings open over the running game, and there are three color themes. *System info* in the settings shows the version, the board configuration, the available space on the SD card, in flash memory, in SRAM and in PSRAM, and a QR code with the link to GitHub. The tune of the splash screen can be turned off, and the menu can click when a button is pressed. Boards with an RP2040 have a text menu.
- **Language.** The console can be set to English or Japanese. Some games follow this setting.

<a name="downloads___"></a>
## Downloads by configuration

Binaries for each configuration are listed below. Binaries for Pico(2) also work for Pico(2)-w. No blinking led however on the -w boards.

### Standalone boards

| Board | Binary | Readme | |
|:--|:--|:--|:--|
| Adafruit Metro RP2350 | [picoNGPPlus_AdafruitMetroRP2350_arm.uf2](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/picoNGPPlus_AdafruitMetroRP2350_arm.uf2) | [Readme](https://github.com/PicoPlus-devel/pico-infonesPlus/blob/main/README.md#adafruit-metro-rp2350) | |
| Adafruit Fruit Jam | [picoNGPPlus_AdafruitFruitJam_arm_piousb.uf2](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/picoNGPPlus_AdafruitFruitJam_arm_piousb.uf2) | [Readme](https://github.com/PicoPlus-devel/pico-infonesPlus/blob/main/README.md#adafruit-fruit-jam)| |
| Adafruit Fruit Jam with the Fruit Jam Touch Deck | [picoNGPPlus_AdafruitFruitJamTouchDeck_arm_piousb.uf2](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/picoNGPPlus_AdafruitFruitJamTouchDeck_arm_piousb.uf2) | [Readme](https://github.com/PicoPlus-devel/pico-infonesPlus#fruit-jam-touch-deck)| |
| PicoPocket and PicoPocket Royale with a Pico 2 | [picoNGPPlus_PicoPocket_arm.uf2](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/picoNGPPlus_PicoPocket_arm.uf2) | [Readme](https://github.com/PicoPlus-devel/pico-infonesPlus#picopocket-and-picopocket-royale) |  |
| PicoPocket and PicoPocket Royale with a Pico **(RP2040)** | [picoNGPPlus_PicoPocketRP2040_arm.uf2](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/picoNGPPlus_PicoPocketRP2040_arm.uf2) | [Readme](https://github.com/PicoPlus-devel/pico-infonesPlus#picopocket-and-picopocket-royale) |  |
| Waveshare RP2350-PiZero | [picoNGPPlus_WaveShareRP2350PiZero_arm_piousb.uf2](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/picoNGPPlus_WaveShareRP2350PiZero_arm_piousb.uf2) | [Readme](https://github.com/PicoPlus-devel/pico-infonesPlus/blob/main/README.md#waveshare-rp2040rp2350-pizero-development-board)| [3-D Printed case](https://github.com/PicoPlus-devel/pico-infonesPlus/blob/main/README.md#3d-printed-case-for-rp2040rp2350-pizero) |
| [SpotPear HDMI](https://spotpear.com/index/product/detail/id/1207.html) | [picoNGPPlus_SpotpearHDMI_pico2_arm.uf2](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/picoNGPPlus_SpotpearHDMI_pico2_arm.uf2) | — | |
| Adafruit Feather RP2040 DVI **(RP2040)** | [picoNGPPlus_AdafruitFeatherDVI_arm.uf2](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/picoNGPPlus_AdafruitFeatherDVI_arm.uf2) | [Readme](https://github.com/PicoPlus-devel/pico-infonesPlus/blob/main/README.md#adafruit-feather-rp2040-with-dvi-hdmi-output-port-setup) | |
| Waveshare RP2040-PiZero **(RP2040)** | [picoNGPPlus_WaveShareRP2040PiZero_arm.uf2](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/picoNGPPlus_WaveShareRP2040PiZero_arm.uf2) | [Readme](https://github.com/PicoPlus-devel/pico-infonesPlus/blob/main/README.md#waveshare-rp2040rp2350-pizero-development-board)| [3-D Printed case](https://github.com/PicoPlus-devel/pico-infonesPlus/blob/main/README.md#3d-printed-case-for-rp2040rp2350-pizero) |

### Breadboard

| Board | Binary | Readme |
|:--|:--|:--|
| Pico 2 | [picoNGPPlus_AdafruitDVISD_pico2_arm.uf2](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/picoNGPPlus_AdafruitDVISD_pico2_arm.uf2) | [Readme](https://github.com/PicoPlus-devel/pico-infonesPlus/blob/main/README.md#raspberry-pi-pico-or-pico-2-setup-with-adafruit-hardware-and-breadboard) |
| Pico 2 W | [picoNGPPlus_AdafruitDVISD_pico2_w_arm.uf2](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/picoNGPPlus_AdafruitDVISD_pico2_w_arm.uf2) | [Readme](https://github.com/PicoPlus-devel/pico-infonesPlus/blob/main/README.md#raspberry-pi-pico-or-pico-2-setup-with-adafruit-hardware-and-breadboard) |
| Pimoroni Pico Plus 2 | [picoNGPPlus_AdafruitDVISD_pico2_arm.uf2](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/picoNGPPlus_AdafruitDVISD_pico2_arm.uf2) | [Readme](https://github.com/PicoPlus-devel/pico-infonesPlus/blob/main/README.md#raspberry-pi-pico-or-pico-2-setup-with-adafruit-hardware-and-breadboard) |
| Pico **(RP2040)** | [picoNGPPlus_AdafruitDVISD_pico_arm.uf2](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/picoNGPPlus_AdafruitDVISD_pico_arm.uf2) | [Readme](https://github.com/PicoPlus-devel/pico-infonesPlus/blob/main/README.md#raspberry-pi-pico-or-pico-2-setup-with-adafruit-hardware-and-breadboard) |


### PCB Pico2

| Board | Binary | Readme |
|:--|:--|:--|
| Pico 2 | [picoNGPPlus_AdafruitDVISD_pico2_arm.uf2](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/picoNGPPlus_AdafruitDVISD_pico2_arm.uf2) | [Readme](https://github.com/PicoPlus-devel/pico-infonesPlus#pcb-with-raspberry-pi-pico-or-pico-2-and-pimoroni-pico-plus-2) |
| Pico 2 W | [picoNGPPlus_AdafruitDVISD_pico2_w_arm.uf2](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/picoNGPPlus_AdafruitDVISD_pico2_w_arm.uf2) | [Readme](https://github.com/PicoPlus-devel/pico-infonesPlus#pcb-with-raspberry-pi-pico-or-pico-2-and-pimoroni-pico-plus-2) |
| Pico **(RP2040)** | [picoNGPPlus_AdafruitDVISD_pico_arm.uf2](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/picoNGPPlus_AdafruitDVISD_pico_arm.uf2) | [Readme](https://github.com/PicoPlus-devel/pico-infonesPlus#pcb-with-raspberry-pi-pico-or-pico-2-and-pimoroni-pico-plus-2) |

PCB with NES controller ports: [pico_nesPCB_v2.6.zip](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/pico_nesPCB_v2.6.zip)

PCB with SNES controller ports: [pico_nesPCB_v2.8_SNES_PORTS.zip](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/pico_nesPCB_v2.8_SNES_PORTS.zip)

3D-printed case designs for PCB:

[https://www.thingiverse.com/thing:6689537](https://www.thingiverse.com/thing:6689537). 
For the latest two player PCB 2.0, you need:

- Top_v2.0_with_Bootsel_Button.stl. This allows for software upgrades without removing the cover. (*)
- Base_v2.0.stl
- Power_Switch.stl.
(*) in case you don't want to access the bootsel button on the Pico, you can choose Top_v2.0.stl

### PCB WS RP2350-Zero (PCB required)

| Board | Binary | Readme |
|:--|:--|:--|
| Waveshare RP2350-Zero | [picoNGPPlus_WaveShareRP2350ZeroWithPCB_arm.uf2](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/picoNGPPlus_WaveShareRP2350ZeroWithPCB_arm.uf2) | [Readme](https://github.com/PicoPlus-devel/pico-infonesPlus/blob/main/README.md#pcb-with-waveshare-rp2040rp2350-zero) |

PCB: [Gerber_PicoNES_Mini_PCB_v2.0.zip](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/Gerber_PicoNES_Mini_PCB_v2.0.zip)

3D-printed case designs for PCB WS2XX0-Zero:
[https://www.thingiverse.com/thing:7041536](https://www.thingiverse.com/thing:7041536)

### PCB Waveshare RP2350-USBA with PCB
[Binary](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/picoNGPPlus_WaveShare2350USBA_arm_piousb.uf2)

PCB: [Gerber_PicoNES_Micro_v1.2.zip](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/Gerber_PicoNES_Micro_v1.2.zip)

[Readme](https://github.com/PicoPlus-devel/pico-infonesPlus/blob/main/README.md#pcb-with-waveshare-rp2350-usb-a)

[Build guide](https://www.instructables.com/PicoNES-RaspberryPi-Pico-Based-NES-Emulator/)


### Pimoroni Pico DV

| Board | Binary | Readme |
|:--|:--| :--|
| Pico 2/Pico 2 w | [picoNGPPlus_PimoroniDVI_pico2_arm.uf2](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/picoNGPPlus_PimoroniDVI_pico2_arm.uf2) | [Readme](https://github.com/PicoPlus-devel/pico-infonesPlus/blob/main/README.md#raspberry-pi-pico-or-pico-2-setup-for-pimoroni-pico-dv-demo-base) |
| Pimoroni Pico Plus 2 | [picoNGPPlus_PimoroniDVI_pico2_arm.uf2](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/picoNGPPlus_PimoroniDVI_pico2_arm.uf2) | [Readme](https://github.com/PicoPlus-devel/pico-infonesPlus/blob/main/README.md#raspberry-pi-pico-or-pico-2-setup-for-pimoroni-pico-dv-demo-base) |
| Pico **(RP2040)** | [picoNGPPlus_PimoroniDVI_pico_arm.uf2](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/picoNGPPlus_PimoroniDVI_pico_arm.uf2) | [Readme](https://github.com/PicoPlus-devel/pico-infonesPlus/blob/main/README.md#raspberry-pi-pico-or-pico-2-setup-for-pimoroni-pico-dv-demo-base) |

> [!NOTE]
> On Pico W and Pico2 W, the CYW43 driver (used only for blinking the onboard LED) causes a DMA conflict with I2S audio on the Pimoroni Pico DV Demo Base, leading to emulator lock-ups. For now, no Pico W or Pico2 W binaries are provided; please use the Pico or Pico2 binaries instead.

### Murmulator M1

For more info about the Murmulator see this website: https://murmulator.ru/ and [#150](https://github.com/PicoPlus-devel/pico-infonesPlus/issues/150)

| Board | Binary |
|:--|:--|
| Pico 2/Pico 2 w | [picoNGPPlus_MurmulatorM1_pico2_arm.uf2](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/picoNGPPlus_MurmulatorM1_pico2_arm.uf2) |

### Murmulator M2

For more info about the Murmulator see this website: https://murmulator.ru/ and [#150](https://github.com/PicoPlus-devel/pico-infonesPlus/issues/150)

| Board | Binary |
|:--|:--|
| Murmulator M2 (RP2350) | [picoNGPPlus_MurmulatorM2_arm.uf2](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/picoNGPPlus_MurmulatorM2_arm.uf2) |

### Olimex RP2040-PICO-PC

| Board | Binary |
|:--|:--|
| Pico 2 | [picoNGPPlus_OlimexPicoPC_arm.uf2](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/picoNGPPlus_OlimexPicoPC_arm.uf2) |

There is no Pico 2 W binary for this board.

### Pico Computer 3

For more info about the Pico Computer 3 see https://github.com/UKTailwind/Pico-Computer-3

| Board | Binary |
|:--|:--|
| Pico Computer 3 (PC3) | [picoNGPPlus_PicoComputer3_arm.uf2](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/picoNGPPlus_PicoComputer3_arm.uf2) |

### PCB Waveshare RP2350-PiZero

For more info about this PCB, designed by Liu Szuping, see [PCB with Waveshare RP2350-PiZero](https://github.com/PicoPlus-devel/pico-infonesPlus#pcb-with-waveshare-rp2350-pizero). The PCB design is not yet available.

| Board | Binary |
|:--|:--|
| Waveshare RP2350-PiZero (*) | [picoNGPPlus_WaveShareRP2350PiZeroLiuPCB_arm_piousb.uf2](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/picoNGPPlus_WaveShareRP2350PiZeroLiuPCB_arm_piousb.uf2) |

This binary is only for the RP2350-PiZero on this PCB.

(*) If you fitted this board with PSRAM and it has a non-Winbond flash chip, apply the [flash_config fix](https://github.com/PicoPlus-devel/pico-infonesPlus#psram-with-a-non-winbond-flash-chip) before flashing the emulator.

### Other downloads

- Metadata: [NGPMetadata.zip](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/NGPMetadata.zip)


Extract the zip file to the root folder of the SD card. Select a game in the menu and press START to show more information and box art. It also contains a bezel for each game, which is shown around the picture on RP2350 boards.

- PCB Gerber files. Upload the zip file unchanged to a PCB manufacturer. See the [PCB README](https://github.com/PicoPlus-devel/pico_shared/blob/main/PCB/README.md) for parts lists and build instructions.
  - PicoNES v2.6, NES controller ports: [pico_nesPCB_v2.6.zip](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/pico_nesPCB_v2.6.zip)
  - PicoNES v2.8, SNES controller ports: [pico_nesPCB_v2.8_SNES_PORTS.zip](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/pico_nesPCB_v2.8_SNES_PORTS.zip)
  - PicoNES Mini (Waveshare RP2350-Zero): [Gerber_PicoNES_Mini_PCB_v2.0.zip](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/Gerber_PicoNES_Mini_PCB_v2.0.zip)
  - PicoNES Micro (Waveshare RP2350-USB-A): [Gerber_PicoNES_Micro_v1.2.zip](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/Gerber_PicoNES_Micro_v1.2.zip)
