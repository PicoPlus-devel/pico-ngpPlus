# pico-ngpPlus, a Neo Geo Pocket and Neo Geo Pocket Color emulator for the Raspberry Pi Pico 2 (RP2350) and Pico (RP2040)

pico-ngpPlus is a Neo Geo Pocket and Neo Geo Pocket Color emulator for RP2350 and RP2040 based microcontroller boards like the Raspberry Pi Pico 2 and the Raspberry Pi Pico, with picture and sound over HDMI and games loaded from an SD card. Besides HDMI, LCD screens are supported: the [Fruit Jam Touch Deck](#fruit-jam-touch-deck) and the [PicoPocket handhelds](#picopocket-and-picopocket-royale).

The video output uses the HSTX hardware of the RP2350 where the board configuration supports it, with the [pico_hdmi driver](https://github.com/fliperama86/pico_hdmi) by [@fliperama86](https://github.com/fliperama86). The remaining configurations use PicoDVI, based on [Shuichi Takano's Pico-InfoNes project](https://github.com/shuichitakano/pico-infones), which in turn is based on [PicoDVI](https://github.com/Wren6991/PicoDVI). Sound normally travels with the picture in the HDMI stream. Boards with a DAC or line-out jack can output it separately instead.

Put the games (`.ngp`, `.ngc`) and the optional [metadata](#using-metadata) on a FAT32 or exFAT formatted SD card. The preferred location for the games is `/roms/NGP`. They can be organized in folders. A menu is displayed on which the game to play is selected. The last 20 games started are kept in a [recently played list](#recently-played-games), one button press away in the menu. A BIOS file is not needed. Games are not part of this repository.

> [!NOTE]
> The emulator has not been released yet. Until the first release, build it from source, see [Building from source](#building-from-source).

## Screenshots

Boards with an RP2350 have a [graphical menu](#graphical-menu-rp2350), boards with an RP2040 have a text menu.

| RP2040 | RP2350 |
|:--:|:--:|
| <img src="assets/screenshots/list_rp2040.png" width="400" alt="RP2040: the list of games as text, with Crush Roller selected"> | <img src="assets/screenshots/list_rp2350.png" width="400" alt="RP2350: the list of games, with the box art and details of Metal Slug - 1st Mission beside it"> |
| Game list | Game list with box art |
| <img src="assets/screenshots/settings_rp2040.png" width="400" alt="RP2040: the settings menu during a game"> | <img src="assets/screenshots/settings_rp2350.png" width="400" alt="RP2350: the settings menu over a running game"> |
| Settings during a game | Settings over the running game |
| <img src="assets/screenshots/splash_rp2040.png" width="400" alt="RP2040: the splash screen with the credits"> | <img src="assets/screenshots/splash_rp2350.png" width="400" alt="RP2350: the splash screen, with a game playing on a Neo Geo Pocket"> |
| Splash screen | Splash screen |

## Getting started

1. **Choose a configuration.** The possible configurations are listed under [Hardware](#hardware), each with a link to its setup instructions. The memory of the board determines how large a game can be; the same section gives the sizes.
2. **Flash the emulator.** Download the `.uf2` for your configuration from the [Releases](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest) page; the table at the end of that page gives the file name for each board. Hold BOOTSEL, connect the board over USB, and copy the `.uf2` onto the `RP2350` drive that appears; on an RP2040 board, the drive is named `RPI-RP2`.
3. **Prepare the SD card.** Format a microSD card as FAT32 (recommended) or exFAT and copy the games (`.ngp`, `.ngc`) to `/roms/NGP`. Subfolders are supported. A BIOS file is not needed. The games are not part of this project, and holding the rights to them is the user's responsibility.
4. **Add metadata (optional).** The metadata pack adds box art and information about the games; see [Using metadata](#using-metadata).
5. **Play.** Insert the card, connect a controller and power on the board. In the menu, **UP** and **DOWN** choose a game, **A** starts it, **START** shows information about it, and **SELECT** opens the settings menu. During a game, **SELECT** + **START** opens the settings menu, which also has the entry to quit the game. Quit the game before switching off the board: saves are written to the SD card at that moment.

## System requirements - What do you need?

> [!NOTE]
> For detailed instructions and specific configurations, see the [Pico-InfonesPlus sister project](https://github.com/PicoPlus-devel/pico-infonesPlus).

### Hardware

One of the boards below, a display with an HDMI input and an SD card. The Fruit Jam can also use the [Fruit Jam Touch Deck](#fruit-jam-touch-deck) display instead of a monitor. The [PicoPocket and PicoPocket Royale](#picopocket-and-picopocket-royale) handhelds have a display of their own. A USB game controller is the easiest way to play, but legacy controllers work too, see [Gamepad and keyboard usage](#gamepad-and-keyboard-usage).

All boards play both Neo Geo Pocket and Neo Geo Pocket Color games. The size of the games a board can hold depends on its memory:

| Board | Largest games |
| --- | --- |
| Boards with PSRAM | 4 MB, which is every game. Games are loaded into PSRAM. |
| RP2350 with 4 MB of flash, without PSRAM (Pico 2) | 2 MB |
| RP2040 with 2 MB of flash (Pico) | 1 MB |

On a board without PSRAM, a game is written to the flash memory before it starts.

#### RP2350 boards

| Configuration | Setup | Notes |
| --- | --- | --- |
| **Raspberry Pi Pico 2 / Pico 2 W** on a breadboard with the [Adafruit DVI breakout](https://www.adafruit.com/product/4984) and [Adafruit microSD breakout](https://www.adafruit.com/product/254) | [Setup](https://github.com/PicoPlus-devel/pico-infonesPlus/blob/main/README.md#raspberry-pi-pico-or-pico-2-setup-with-adafruit-hardware-and-breadboard) | No soldering required. |
| **Raspberry Pi Pico 2 / Pico 2 W** on the [PicoNES PCB](#picones-pcb) | [Setup](https://github.com/PicoPlus-devel/pico-infonesPlus/blob/main/README.md#pcb-with-raspberry-pi-pico-or-pico-2-and-pimoroni-pico-plus-2) | Same binary as the breadboard build. Console-style carrier with controller ports and an optional 3D printed case. |
| **Raspberry Pi Pico 2** on a [Pimoroni Pico DV Demo Base](https://shop.pimoroni.com/products/pimoroni-pico-dv-demo-base?variant=39494203998291) | [Setup](https://github.com/PicoPlus-devel/pico-infonesPlus/blob/main/README.md#raspberry-pi-pico-or-pico-2-setup-for-pimoroni-pico-dv-demo-base) | Audio can be switched to the line-out jack. Use the Pico 2 binary on a Pico 2 W as well: the onboard LED driver conflicts with I2S audio here, so no W build is published. |
| [**Pimoroni Pico Plus 2**](https://shop.pimoroni.com/products/pimoroni-pico-plus-2?variant=42092668289107) | Use the breadboard or Pimoroni Pico DV Demo Base setup | Roms are loaded into the onboard PSRAM instead of flash. Fits the [PicoNES PCB](#picones-pcb) v2.6 or v2.8, provided male headers are soldered on. |
| [**Adafruit Metro RP2350**](https://www.adafruit.com/product/6003), also [with PSRAM](https://www.adafruit.com/product/6267) | [Setup](https://github.com/PicoPlus-devel/pico-infonesPlus/blob/main/README.md#adafruit-metro-rp2350) | With PSRAM fitted, roms are loaded into PSRAM instead of flash. Works fine without it. |
| [**Adafruit Fruit Jam**](https://www.adafruit.com/product/6200) | [Setup](https://github.com/PicoPlus-devel/pico-infonesPlus/blob/main/README.md#adafruit-fruit-jam) | Nothing else needed but a USB gamepad. Built-in speaker with volume control and a NeoPixel VU meter. Roms are loaded into PSRAM. |
| [**Adafruit Fruit Jam**](https://www.adafruit.com/product/6200) with the [**Fruit Jam Touch Deck 2.8"**](https://www.adafruit.com/product/6562) | [Fruit Jam Touch Deck](#fruit-jam-touch-deck) | The display plugs onto the Fruit Jam and is used instead of a monitor. Otherwise as the Fruit Jam. |
| [**PicoPocket**](https://github.com/Megazoids-Hut/PicoPocket) and [**PicoPocket Royale**](https://github.com/Megazoids-Hut/PicoPocket-Royale) handhelds with a Pico 2 | [PicoPocket and PicoPocket Royale](#picopocket-and-picopocket-royale) | Built-in display, buttons and speaker. No PSRAM. |
| [**Waveshare RP2350-PiZero**](https://www.waveshare.com/rp2350-pizero.htm) | [Setup](https://github.com/PicoPlus-devel/pico-infonesPlus/blob/main/README.md#waveshare-rp2040rp2350-pizero-development-board) | Supports the optional PSRAM chip. [3D printed case](https://github.com/PicoPlus-devel/pico-infonesPlus/blob/main/README.md#3d-printed-case-for-rp2040rp2350-pizero) available. |
| **Waveshare RP2350-Zero** on the [PicoNES Mini PCB](#picones-mini-pcb) | [Setup](https://github.com/PicoPlus-devel/pico-infonesPlus/blob/main/README.md#pcb-with-waveshare-rp2040rp2350-zero) | PCB required, advanced soldering. |
| **Waveshare RP2350-USB-A** on the [PicoNES Micro PCB](#picones-micro-pcb) | [Setup](https://github.com/PicoPlus-devel/pico-infonesPlus/blob/main/README.md#pcb-with-waveshare-rp2350-usb-a) | PCB required, USB controller only. The most demanding of the three builds. |
| [**SpotPear HDMI**](https://spotpear.com/index/product/detail/id/1207.html) | — | No setup section; wire the board according to its own documentation. |
| **Murmulator M1** with a Pico 2 | — | See [murmulator.ru](https://murmulator.ru). Untested by me, please report any issues. |
| **Murmulator M2** | — | RP2350 only. See [murmulator.ru](https://murmulator.ru). Untested by me, please report any issues. |
| [**Olimex RP2040-PICO-PC**](https://www.olimex.com/Products/MicroPython/PICO/RP2040-PICO-PC/) with a Raspberry Pi Pico 2 | [Setup](https://github.com/PicoPlus-devel/pico-infonesPlus/blob/main/README.md#olimex-rp2040-pico-pc) | Sound through HDMI and the audio jack. USB controller on the USB-A port, NES or SNES controller on the UEXT connector. No Pico 2 W binary. |
| [**Pico Computer 3**](https://github.com/UKTailwind/Pico-Computer-3) | [Setup](https://github.com/PicoPlus-devel/pico-infonesPlus/blob/main/README.md#pico-computer-3) | Roms are loaded into the onboard PSRAM. Sound through HDMI or the audio jack. USB controllers on the USB-A ports, NES or SNES controllers and a Wii Classic controller on the I/O header. The pin assignment may still change. |
| [**PCB for the Waveshare RP2350-PiZero**](https://github.com/PicoPlus-devel/pico-infonesPlus#pcb-with-waveshare-rp2350-pizero), designed by Liu Szuping | [Setup](https://github.com/PicoPlus-devel/pico-infonesPlus/blob/main/README.md#pcb-with-waveshare-rp2350-pizero) | Sound through HDMI or the audio jack. USB controller on the PIO-USB port, NES or SNES controllers in the controller ports, or Bluetooth controllers through an ESP32 module running [BlueRetro](https://github.com/darthcloud/blueretro). Supports the optional PSRAM chip. The PCB design is not yet available. |

#### RP2040 boards

| Configuration | Setup |
| --- | --- |
| **Raspberry Pi Pico** on a breadboard with the [Adafruit DVI breakout](https://www.adafruit.com/product/4984) and [Adafruit microSD breakout](https://www.adafruit.com/product/254), or on the [PicoNES PCB](#picones-pcb) | [Setup](https://github.com/PicoPlus-devel/pico-infonesPlus/blob/main/README.md#raspberry-pi-pico-or-pico-2-setup-with-adafruit-hardware-and-breadboard) |
| **Raspberry Pi Pico** on a [Pimoroni Pico DV Demo Base](https://shop.pimoroni.com/products/pimoroni-pico-dv-demo-base?variant=39494203998291) | [Setup](https://github.com/PicoPlus-devel/pico-infonesPlus/blob/main/README.md#raspberry-pi-pico-or-pico-2-setup-for-pimoroni-pico-dv-demo-base) |
| [**Adafruit Feather RP2040 DVI**](https://www.adafruit.com/product/5710) with an SD reader | [Setup](https://github.com/PicoPlus-devel/pico-infonesPlus/blob/main/README.md#adafruit-feather-rp2040-with-dvi-hdmi-output-port-setup) |
| [**Waveshare RP2040-PiZero**](https://www.waveshare.com/rp2040-pizero.htm) | [Setup](https://github.com/PicoPlus-devel/pico-infonesPlus/blob/main/README.md#waveshare-rp2040rp2350-pizero-development-board) |
| [**PicoPocket**](https://github.com/Megazoids-Hut/PicoPocket) and [**PicoPocket Royale**](https://github.com/Megazoids-Hut/PicoPocket-Royale) handhelds with a Pico | [PicoPocket and PicoPocket Royale](#picopocket-and-picopocket-royale) |

The emulator has been tested on the Raspberry Pi Pico and Pico 2 with the Adafruit breakouts and with the Pimoroni Pico DV Demo Base, on the Adafruit Fruit Jam and on the Fruit Jam Touch Deck. The other configurations are built from the same source, but have not been tested with this emulator yet. Please report any problems.

The binary specific for your configuration and the optional PCB Gerber files can be downloaded from the [releases](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest) page.

## Fruit Jam Touch Deck

<img src="assets/TouchDeck.jpg" width="400" alt="The Fruit Jam Touch Deck 2.8-inch display (Rev A) on a Fruit Jam">

The [Adafruit Fruit Jam Touch Deck 2.8"](https://www.adafruit.com/product/6562) is a 320x240 display that plugs onto the Fruit Jam and is used instead of a monitor. There is no HDMI output. Flash `picoNGPPlus_AdafruitFruitJamTouchDeck_arm_piousb.uf2` instead of the Fruit Jam binary.

- Games start at **3x**, where HDMI boards start at Normal. **Picture size** sets the size as on HDMI, scaled to the smaller display: **Normal** shows the game at its original size with the bezel around it, **3x** at 1.5 times its size, which fills most of the display. A size once chosen is saved on the SD card and also applies when the card is used in an HDMI board. Beside an enlarged picture the display shows a narrow bezel: the artwork of the game's own bezel, or the name of the console. The frame rate is then shown in the top left corner of the game picture.
- Screen Mode, Scanline Type, Display Mode, External Audio and Overscan fix in menu are not offered: the display has no scanlines and no overscan, and sound always comes from the speaker or the headphone jack of the Fruit Jam. SELECT + UP/DOWN has no effect.
- The touch screen and the buttons of the Touch Deck are not used.
- The USB-C port of the Fruit Jam appears on a computer as a serial port that carries the emulator's log messages, and in [USB drive mode](#usb-drive-mode) also as a drive.

## PicoPocket and PicoPocket Royale

| PicoPocket | PicoPocket Royale |
|:--|:--|
| <img src="assets/PicoPocket.jpg" height="320" alt="A PicoPocket handheld"> | <img src="assets/PicoPocketRoyale.jpg" height="320" alt="A PicoPocket Royale with the pico-infonesPlus menu on its display"> |
| Photo: [Megazoid](https://github.com/Megazoids-Hut) | Photo: [Gavin Knight](https://github.com/DynaMight1124) |

The [PicoPocket](https://github.com/Megazoids-Hut/PicoPocket) and the [PicoPocket Royale](https://github.com/Megazoids-Hut/PicoPocket-Royale) are handhelds by Megazoid's Hut, built around a Raspberry Pi Pico or Pico 2, with a 320x240 display, a D-pad, four buttons, a speaker and a microSD card slot. The PicoPocket is also described on [Hackster.io](https://www.hackster.io/megazoid/picopocket-cb00f7). The file depends on the board inside the handheld, not on the model: `picoNGPPlus_PicoPocket_arm.uf2` for a Pico 2 (RP2350), or `picoNGPPlus_PicoPocketRP2040_arm.uf2` for a Pico (RP2040).

- **Buttons:** B is the A button of the console and A its B button. X (top left) is SELECT and Y (top right) is START, the Option button of the console, so X + Y opens the settings menu.
- **Colors:** the display of the PicoPocket (2 inch) needs its colors inverted, the display of the PicoPocket Royale (2.8 inch) does not. Colors are not inverted by default. If the picture looks like a photographic negative, set **Invert Colors** in the settings menu to ON. The choice is stored in `/lcd.txt` on the SD card and applies to every emulator and to [pico-bootLoader](https://github.com/PicoPlus-devel/pico-bootLoader). The file can also be written on a computer: the line `INVERT=1` inverts the colors, `INVERT=0` does not.
- **Picture size** works as on the [Fruit Jam Touch Deck](#fruit-jam-touch-deck). With a Pico there is no bezel around the picture.
- **Sound:** through the speaker, and on the PicoPocket Royale also through the headphone jack. *Volume* in the settings menu, or START + LEFT/RIGHT during a game, sets the level.
- **No PSRAM:** games are copied from the SD card into flash memory before they start.

Support for these handhelds was contributed by Gavin Knight ([DynaMight1124](https://github.com/DynaMight1124)).

## Custom PCBs

Four community PCB designs turn a supported board and its breakouts into a small console. Nothing changes in the firmware: flash the binary for that configuration. Parts lists, ordering instructions, assembly notes, the pin assignment, the 3D-printed cases and the older design versions are described in the [PCB README](https://github.com/PicoPlus-devel/pico_shared/blob/main/PCB/README.md). The Gerber files are attached to every [release](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest) of this project.

| Design | Picture | Controller ports | Board it carries | Build | Designed by |
| --- | --- | --- | --- | --- | --- |
| [PicoNES v2.6](#picones-pcb) | <img src="https://raw.githubusercontent.com/PicoPlus-devel/pico_shared/main/PCB/images/picones_v2.6_assembled.jpg" width="240" alt="PicoNES v2.6 with a Pimoroni Pico Plus 2"><br><sub>See note</sub> | 2 × NES | Pico 2, Pico 2 W, Pimoroni Pico Plus 2 or an original Pico | `-c2` | [John Edgar Park](https://twitter.com/johnedgarpark) |
| [PicoNES v2.8](#picones-pcb) | <img src="https://raw.githubusercontent.com/PicoPlus-devel/pico_shared/main/PCB/images/picones_v2.8s_assembled.jpg" width="240" alt="PicoNES v2.8 with SNES controller ports"><br><sub>See note</sub> | 2 × SNES | Pico 2, Pico 2 W, Pimoroni Pico Plus 2 or an original Pico | `-c2` | [John Edgar Park](https://twitter.com/johnedgarpark) |
| [PicoNES Mini](#picones-mini-pcb) | <img src="https://github.com/user-attachments/assets/13933b1d-af00-402e-a0a0-8456de4a82da" width="240" alt="PicoNES Mini"> | 2 × NES | Waveshare RP2350-Zero | `-c6` | [Gavin Knight](https://github.com/DynaMight1124) |
| [PicoNES Micro](#picones-micro-pcb) | <img src="https://github.com/user-attachments/assets/59c8a31b-dc3e-47b0-8ffb-89e1eab2a75b" width="240" alt="PicoNES Micro"> | None, USB controller only | Waveshare RP2350-USB-A | `-c9` | [Gavin Knight](https://github.com/DynaMight1124) |

> [!NOTE]
> The PicoNES v2.6 and v2.8 are shown with a Pimoroni Pico Plus 2. A Raspberry Pi Pico 2, Pico 2 W or original Pico can also be fitted.

A fifth design, the [PCB for the Waveshare RP2350-PiZero](https://github.com/PicoPlus-devel/pico-infonesPlus#pcb-with-waveshare-rp2350-pizero) by Liu Szuping, is supported by the emulator, but the design is not yet available.

| <img src="assets/WaveShareRP2350PiZeroLiuPCB_top.jpg" width="380" alt="The PCB seen from above, with the RP2350-PiZero, the ESP32 module, two NES and two SNES controller ports"> | <img src="assets/WaveShareRP2350PiZeroLiuPCB_inuse.jpg" width="380" alt="The PCB in use, with a DualShock 4 controller"> |
|:--:|:--:|
| <img src="assets/WaveShareRP2350PiZeroLiuPCB_side.jpg" width="380" alt="The PCB seen from the side"> | <img src="assets/WaveShareRP2350PiZeroLiuPCB_front.jpg" width="380" alt="The front of the PCB, with its HDMI port below the RP2350-PiZero"> |

> [!NOTE]
> Sellers on AliExpress have copied the PicoNES design and sell ready-made boards. For questions about those, contact the seller.

### PicoNES PCB

The PicoNES PCB carries the microcontroller board, the DVI and microSD breakouts and two controller ports. It comes in two versions, which differ only in the controller ports: **v2.6** with NES controller ports and **v2.8** with SNES controller ports.

A Pico 2, Pico 2 W or original Pico can be soldered flat onto the PCB or mounted on male pin headers. A [Pimoroni Pico Plus 2](https://shop.pimoroni.com/products/pimoroni-pico-plus-2?variant=42092668289107) must be mounted on pin headers, because the SP/CE connector on its back prevents it from lying flat. Optional female socket headers, soldered into the PCB, let the board be plugged in and swapped without desoldering. An original Pico holds smaller games only, see [Running on the Raspberry Pi Pico (RP2040)](#running-on-the-raspberry-pi-pico-rp2040).

Controllers on the GPIO controller ports:

- **v2.8:** original SNES controllers plug in directly.
- **v2.6:** NES controllers plug in directly. A SNES controller works as well, but needs a [SNES-to-NES adapter cable](https://nl.aliexpress.com/item/1005007923169070.html) or [one you make yourself](http://www.neshq.com/hardmods/snes_to_nes_controller.txt).

The parts lists and assembly notes are in the PCB README: [PicoNES v2.6](https://github.com/PicoPlus-devel/pico_shared/blob/main/PCB/README.md#picones-v26-nes-controller-ports) and [PicoNES v2.8](https://github.com/PicoPlus-devel/pico_shared/blob/main/PCB/README.md#picones-v28-snes-controller-ports).

| NES controller ports (v2.6) | SNES controller ports (v2.8) |
| --------------------------- | ---------------------------- |
| <img src="https://raw.githubusercontent.com/PicoPlus-devel/pico_shared/main/PCB/images/picones_v2.6_assembled.jpg" width="400" alt="PicoNES v2.6 with NES controller ports"> | <img src="https://raw.githubusercontent.com/PicoPlus-devel/pico_shared/main/PCB/images/picones_v2.8s_assembled.jpg" width="400" alt="PicoNES v2.8 with SNES controller ports"> |

#### About the second controller port

The console is a handheld for one player. The controllers in both ports play the same game, so populating one port is enough unless you also run [pico-infonesPlus](https://github.com/PicoPlus-devel/pico-infonesPlus) or another two-player emulator on the same board.

#### Which binary to flash

- Pico 2 **and** Pimoroni Pico Plus 2 — `picoNGPPlus_AdafruitDVISD_pico2_arm.uf2`
- Pico 2 W — `picoNGPPlus_AdafruitDVISD_pico2_w_arm.uf2`
- Original Pico — `picoNGPPlus_AdafruitDVISD_pico_arm.uf2`

The Pimoroni Pico Plus 2 needs no separate build. The emulator reads the real flash size from the chip at boot and detects PSRAM at runtime, so the same `pico2` image adapts to whichever board is plugged in.

#### What the Pimoroni Pico Plus 2 adds

The Pimoroni Pico Plus 2 brings 8 MB of PSRAM and 16 MB of flash. The PSRAM is what you notice: roms are loaded into it and a game starts the moment you select it, instead of after the wait a plain Pico 2 needs to write the rom to its flash.

#### 3D printed case

Gavin Knight ([DynaMight1124](https://github.com/DynaMight1124)) designed an NES-like case for the v2.6 PCB: [thingiverse.com/thing:6689537](https://www.thingiverse.com/thing:6689537). It does not fit the v2.8 PCB. Two top covers are available, one with a button that presses the BOOTSEL button for firmware updates and one without. All parts are shown in the [PCB README](https://github.com/PicoPlus-devel/pico_shared/blob/main/PCB/README.md#3d-printed-case). For questions about the case, please contact the designer on the Thingiverse page.

> [!IMPORTANT]
> If the Pico is mounted with male headers, download the **latest** top cover. Headers raise the Pico, and only the newest cover leaves room for the USB cable — the older ones assume a Pico soldered flat onto the PCB.

| Top cover | Base |
| --------- | ---- |
| <img src="https://github.com/user-attachments/assets/c6205db3-580e-41e9-83e4-66c9534c6519" width="380" alt="Top cover"> | <img src="https://github.com/user-attachments/assets/256bbd1b-b6db-485d-a59c-fd22fd017887" width="380" alt="Base with the PCB fitted"> |

### PicoNES Mini PCB

The PicoNES Mini, by Gavin Knight ([DynaMight1124](https://github.com/DynaMight1124)), is a smaller PCB for a Waveshare RP2350-Zero, with two NES controller ports. It uses cheaper components that are harder to solder, and is recommended only for builders with good soldering skills.

Flash `picoNGPPlus_WaveShareRP2350ZeroWithPCB_arm.uf2`. The design also exists in an RP2040-Zero flavour, for which this project publishes no binary — use an RP2350-Zero.

The parts list and build instructions are in the [Instructables guide, step 1](https://www.instructables.com/PicoNES-RaspberryPi-Pico-Based-NES-Emulator/#step1). See also [PicoNES Mini](https://github.com/PicoPlus-devel/pico_shared/blob/main/PCB/README.md#picones-mini-waveshare-rp2040-zero--rp2350-zero) in the PCB README. The 3D-printed case is available on [Thingiverse](https://www.thingiverse.com/thing:7041536).

<img src="https://github.com/user-attachments/assets/732384bd-062d-43ca-97cb-a16a39607c41" width="480" alt="PicoNES Mini in its 3D-printed case">

### PicoNES Micro PCB

The PicoNES Micro, by Gavin Knight ([DynaMight1124](https://github.com/DynaMight1124)), is a very small PCB for the Waveshare RP2350-USB-A, for one player with a USB controller, which is all this emulator needs. It uses 0603-size SMD components and requires micro-soldering skills.

Flash `picoNGPPlus_WaveShare2350USBA_arm_piousb.uf2`. The game controller plugs into the USB-A port; the USB-C port is for power and for flashing the firmware.

The parts list, build instructions and case are in the [Instructables guide, steps 2 and 3](https://www.instructables.com/PicoNES-RaspberryPi-Pico-Based-NES-Emulator/#step2). See also [PicoNES Micro](https://github.com/PicoPlus-devel/pico_shared/blob/main/PCB/README.md#picones-micro-waveshare-rp2350-usb-a) in the PCB README.

<img src="https://github.com/user-attachments/assets/1d6051f2-1393-40e1-aad0-e39ffb7717a0" width="480" alt="PicoNES Micro in its 3D-printed case">

## Running on the Raspberry Pi Pico (RP2040)

Games run at full speed on the original Pico, in color and with sound. There are three differences with the Pico 2:

- **Size of the games.** With 2 MB of flash, a Pico holds games of up to 1 MB. Games that do not fit are left out of the list in the menu.
- **No bezels.** The RP2040 does not have enough memory for a bezel around the picture. Box art and game info are shown in the menu.
- **Black picture.** On boards with HDMI, the picture can turn black for a moment when a game starts or ends, or when the settings menu is opened or closed. This is harmless.

RP2040 images are the ones without `pico2` in the file name:

| Board | File |
| --- | --- |
| Pimoroni Pico DV Demo Base | `picoNGPPlus_PimoroniDVI_pico_arm.uf2` |
| Adafruit DVI + microSD breakout, or the PCB | `picoNGPPlus_AdafruitDVISD_pico_arm.uf2` |
| Adafruit Feather RP2040 DVI + SD Wing | `picoNGPPlus_AdafruitFeatherDVI_arm.uf2` |
| Waveshare RP2040-PiZero | `picoNGPPlus_WaveShareRP2040PiZero_arm.uf2` |
| PicoPocket and PicoPocket Royale with a Pico | `picoNGPPlus_PicoPocketRP2040_arm.uf2` |

# Gamepad and keyboard usage

The button mapping of the different controllers is shown below. A USB keyboard can also be used.

|     | (S)NES | Genesis | XInput | Dual Shock/Sense | Wii Classic |
| --- | ------ | ------- | ------ | ---------------- | ----------- |
| Button1 | B (*)  |    A    |   A    |    X             |   B         |
| Button2 | A  |    B    |   B    |   Circle         |   A         |
| Button3 | X (SNES only) | C | Y | Triangle    |   X         |
| Select  | select | Mode or C | Select | Select     |   Select    |

(*) On SNES USB-controller press Y once to activate the B-button.

In a game, Button1 is the A button of the console and Button2 its B button, so that A is on the left and B on the right, as on the console. START is the Option button. With the **Button Layout** setting in the settings menu set to **SNES**, a controller with four face buttons uses its left and bottom button instead: Y and B on a SNES controller, X and A on XInput, Square and Cross on DualShock/DualSense, y and b on a Wii Classic controller. The menu and the button combinations are not affected. NES and Genesis controllers keep their buttons. A NES Classic controller on the Wii port cannot be told apart from a Wii Classic controller; use **NES**, the default, with it.

> [!NOTE]
> An original NES controller has no Button3. Everything reachable with it can also be reached from the settings menu.

## in menu

- UP/DOWN: Next/previous item in the menu.
- LEFT/RIGHT: next/previous page.
- Button2 : Open folder/flash and start game.
- Button1 : Back to parent folder.
- Button3 : Open the [recently played list](#recently-played-games).
- START: Show metadata and box art (when available).
- SELECT: Opens a setting menu. Here you can change settings like screen mode, scanlines, framerate display, the colors of the menu, the overscan fix for the menus, [USB drive mode](#usb-drive-mode) and other board specific settings. Settings can also be changed in-game by pressing some button combinations as explained below. The settings menu can also be opened in-game.

**Overscan fix in menu** is meant for TVs that cut off the edges of the picture: **Rows** leaves the top and bottom text rows of the menus blank, **Rows & columns** also leaves the first and last columns blank. The effect is shown while the setting is changed, and it applies to the menus only, not to the game picture. On RP2040 boards, the color palette is shown only while one of the two menu color entries is selected, which leaves room for more entries on one page. In the text menu of RP2040 boards, SELECT on any setting jumps straight to the SAVE/CANCEL/DEFAULT row, and changes are only applied when **SAVE** is selected. The [graphical menu](#graphical-menu-rp2350) saves them when the settings are closed.

**Reboot** in the settings menu restarts the board. During a game the button must be pressed twice, because progress that has not been saved is lost. The entry is not present when running under pico-bootLoader, where **Return to boot loader** does the same.

**System info** in the settings menu, on RP2350 boards with the graphical menu, shows the version, the board the program was built for (its name and `HW_CONFIG` number), a QR code that links to this repository, and the available space and size of the SD card, the flash memory, the internal SRAM and, when it is fitted, PSRAM. The available flash memory is the room for a game, whether or not a game is stored there.

### Graphical menu (RP2350)

![The graphical menu: list of games, game information, settings during a game and splash screen](assets/screenshots/menu.png)

On RP2350 boards the menu is graphical. RP2040 boards have a text menu with the same functions and the same buttons.

- The list shows the box art and details of the selected game. This requires the [metadata pack](#using-metadata); without it a QR code with the download link of the pack is shown. With **Box art in list** in the settings menu turned off, the list uses the full width of the screen; START still shows the game information.
- The settings, the screens opened from them, the save states and messages open in a panel. During a game, the game remains visible around and through the panel. **Border Mode** is called **Border** there. It is listed under *Emulator specific*, with the **Picture size** and the **Language**.
- Changed settings are saved when the settings are closed, also when that is done with an entry such as *Quit game*. **UNDO** takes back the changes made since the settings were opened, and **DEFAULT** restores the default values; SELECT goes to these two buttons. A change that restarts the board asks for confirmation first.
- The colors are selected with **Theme** in the settings menu: *Dark*, *Light* or *NES grey*. RP2040 boards have *Menu Font Color* and *Menu Font Back Color* instead.
- The picture of the splash screen shows a game playing on the Neo Geo Pocket: a title screen and a few seconds of the game, repeated for as long as the splash screen is shown.
- A short tune is played with the splash screen, and the line under the title ends in a firework on its last chord. After that the title changes color. The menu then opens as a circle from the firework. On HDMI and DVI the tune starts 4 seconds after the video signal, because a monitor needs a few seconds before it shows a picture. Any button closes the splash screen and ends the tune. The tune can be turned off with **Startup tune** in the settings menu.
- With **Button clicks** in the settings menu, a short click is heard when a button is pressed in the menu. It is off by default.

## Recently played games

The menu keeps a list of the **last 20 games you started**, most recent first. Open it with **Button3** in the menu, or with the **Recently played** entry at the top of the settings menu. That entry is only there when the settings menu is opened from the menu — a game cannot be started from inside a running game.

> [!NOTE]
> On an original 3-button Genesis Mini controller, C acts as SELECT and opens the settings menu instead. Take the **Recently played** entry there.

In the list:

| Button | Action |
| ------ | ------ |
| UP/DOWN | Select a game. |
| Button2 | Start the highlighted game. |
| Button1 | Close the list and return to the menu. |
| SELECT | Remove the highlighted game from the list. Asks for confirmation first. This only removes the entry, the rom on the SD card is left alone. |
| START | Show [metadata](#using-metadata) and box art (when available). |

Games are added to the list automatically when you start them, so nothing has to be enabled. Starting a game that is already in the list moves it back to the top. The list closes by itself after a minute without input.

The list is kept in **`/recent_NGP.txt`** in the root of the SD card, as plain text with one game per line. It survives a reboot and can be read, edited or deleted on a PC. Deleting the file simply empties the list, and a damaged file is treated as an empty list — unlike the settings file, nothing else is reset. Each emulator running under pico-bootLoader keeps its own list.

If a game was moved, renamed or deleted on the SD card in the meantime, the list says so instead of starting it. Use SELECT to remove such an entry.

On boards **without** PSRAM, one entry can be tagged **[READY]**. That is the game whose rom is currently written to flash, which is the one that starts without waiting for the flashing step described [above](#what-the-pimoroni-pico-plus-2-adds).

## USB drive mode

USB drive mode presents the SD card to a computer as a USB mass storage device, so games can be added or removed without taking the card out of the console. Connect the console to the computer, open the settings menu with SELECT from the menu and choose **USB drive mode**. The card appears on the computer as a removable drive.

The entry is only offered when the settings menu is opened from the menu. It is not available while a game is running: the running game holds its save files open and its rom is mapped out of flash, and letting the computer rewrite the card underneath that would corrupt both.

When you are finished, eject the drive on the computer. The console notices this and leaves USB drive mode by itself. Pressing Button1 on the console leaves as well, for when no computer is attached. If no computer connects within 20 seconds, the console leaves USB drive mode by itself. The rom list is re-read on the way out, so files added from the computer appear without having to restart.

> [!NOTE]
> Transfers are slow. The console is a USB full-speed device and reaches the card a sector at a time over SPI, so copying is far slower than reading the card in a card reader. USB drive mode is meant for adding or replacing a few games. For filling a card, or for copying a large amount of data, take the card out and use a card reader.

Behaviour depends on where controllers are connected on your board.

| Board | Behaviour |
| ----- | --------- |
| Controllers on a separate USB port (boards built with PIO USB, such as the Fruit Jam) | The console's own USB port is free, so controllers keep working and the screen stays on. The menu returns to the rom list when you are done. |
| Controllers on the console's own USB port | That port is the one connected to the computer, so a USB controller cannot be used while the card is mounted. Press Button1 on a controller in the NES controller port, or eject the drive on the computer. The console restarts afterwards. |
| RP2040 boards | As above, and the screen is switched off for as long as the card is mounted. These boards cannot drive the video output while the computer is reading the card. The menu explains this first and lets you go back without mounting anything. |

On the Fruit Jam with the [Touch Deck](#fruit-jam-touch-deck) (HW_CONFIG 19), the USB-C port is also the serial port for log messages. Entering and leaving USB drive mode disconnects and reconnects the port for about a second, as the drive is added to it and removed again.

> [!CAUTION]
> Eject the drive on the computer rather than pressing Button1. Ejecting makes the computer write out anything it still had cached, and the console leaves USB drive mode on its own once it has. Pressing Button1 while the computer still has the drive open can leave files on the card incomplete.

## Emulator (in game)

- SELECT + START, Xbox button: opens the settings menu. From there, you can:
  - Quit the game and return to the SD card menu
  - Adjust settings and resume your game.
- START + UP: Load a saved state.
- START + DOWN: Save the state of the game.
- START + Button2: Toggle framerate display.
- SELECT + UP/SELECT + DOWN: switches screen modes. No effect on the [Fruit Jam Touch Deck](#fruit-jam-touch-deck).
- **Boards with HSTX video, the Fruit Jam Touch Deck and the PicoPocket only**: SELECT + Button1 or Button2: Switch the picture size between Normal and 3x. The size can also be set under *Picture size* in the settings menu. On RP2350 boards a narrow bezel is shown beside the game at 3x: the artwork of the game's own bezel, or the name of the console.
- **Pimoroni Pico DV Demo Base only**: SELECT + LEFT: Switch audio output to the connected speakers on the line-out jack of the Pimoroni Pico DV Demo Base. The speaker setting will be remembered when the emulator is restarted.
- **Fruit Jam, Olimex RP2040-PICO-PC and PicoPocket**: START + LEFT/RIGHT: Adjust the volume of the speaker or audio jack. *Volume* in the settings menu sets it as well; a short tune plays while it is selected.
- **Fruit Jam Only**
  - pushbutton 1 (on board): Mute audio of built-in speaker. Audio is still outputted to the audio jack.
  - SELECT + UP: Toggle scanlines. Not with the Touch Deck, which has no scanlines.
  - pushbutton 2 (on board) or SELECT + RIGHT: Toggles the VU meter on or off. (NeoPixel LEDs light up in sync with the music rhythm)
- **Genesis Mini Controller**: When using a Genesis Mini 3 button controller, press C for SELECT. On the 8-button Genesis controllers, MODE acts as SELECT.
- **USB-keyboard**: When using an USB-Keyboard
  - Cursor keys: up, down, left, right
  - A: Select
  - S: Start
  - Z: Button1
  - X: Button2
  - C: Button3. In the menu this opens the [recently played list](#recently-played-games).

**Language** in the settings menu sets the console to English or Japanese. Some games follow this setting. It applies from the next start of a game.

### Saving

Games that save to their own cartridge do so on the SD card, in `/SAVES`. The file is written when the settings menu is opened and when the game is left, so open the settings menu before switching off the power. It is loaded when the game is started again. Save states are kept in `/SAVESTATES`.

## Using metadata

| RP2040 | RP2350 |
|:--:|:--:|
| <img src="assets/screenshots/info_rp2040.png" width="400" alt="RP2040: box art, details and the start of the description of Crush Roller"> | <img src="assets/screenshots/info_rp2350.png" width="400" alt="RP2350: box art, details and the description of Metal Slug - 1st Mission"> |
| Information screen | Information screen with a description that scrolls |

Download the metadata pack from the [releases page](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/NGPMetadata.zip). It contains box art, game info and a bezel for each game. The menu shows the box art and game info of the selected game. When the screensaver is started, random box art is shown. In a game, the bezel is shown around the picture on RP2350 boards.

- Download pack [here](https://github.com/PicoPlus-devel/pico-ngpPlus/releases/latest/download/NGPMetadata.zip).
  - Extract the zip contents to the **root of the SD card**. Use a card reader for this: the pack consists of thousands of small files, and copying them in [USB drive mode](#usb-drive-mode) takes a very long time.
  - In the menu:
    - Highlight a game and press **START** → show cover art and metadata.
    - The full description: on RP2350 boards UP/DOWN scrolls it by a line and LEFT/RIGHT by a page, on RP2040 boards **SELECT** shows it.
    - Press **Button1** → return to menu.
    - Press **START** or **Button2** → start the game.
  - In a game, **Border Mode** in the settings menu selects the bezel: **Game-Specific**, **Neo Geo Pocket Console** or **Off** (no bezel). With **Game-Specific**, a game without its own bezel shows the console.

| Game-Specific | Neo Geo Pocket Console | Game-Specific, picture size 3x |
| ------- | ------ | ------ |
| <img src="assets/screenshots/border_game.png" width="320" alt="Metal Slug - 2nd Mission with its own bezel"> | <img src="assets/screenshots/border_console.png" width="320" alt="Metal Slug - 2nd Mission in a drawing of the console"> | <img src="assets/screenshots/size_3x.png" width="320" alt="Metal Slug - 2nd Mission at picture size 3x over HDMI, with the outer part of its bezel beside it"> |

The bezels of three other games:

| Samurai Shodown! 2 | King of Fighters R-2 | Crush Roller |
| ------- | ------ | ------ |
| <img src="assets/screenshots/bezel_samurai.png" width="320" alt="Samurai Shodown! 2 with its bezel"> | <img src="assets/screenshots/bezel_kof.png" width="320" alt="King of Fighters R-2 with its bezel"> | <img src="assets/screenshots/bezel_crush.png" width="320" alt="Crush Roller with its bezel"> |

The files are named after the CRC32 checksum of the game, in `/Metadata/NGP`. On RP2350 boards the menu keeps the checksums it has calculated in `/Metadata/NGP/romcrc.dat` (64.5 KB), so a game is read only once. The file can be deleted at any time; it is then created again. `tools/mkmetadata.py` makes the pack from the sources listed under [Credits](#credits). For the game information it needs the Client ID and secret of an [IGDB](https://api-docs.igdb.com/) account, which are passed as environment variables.

## Building from source

Use the `bld.sh` script to build the project on Ubuntu Linux or WSL on Windows. The Pico SDK and the ARM toolchain are required, and Pico-PIO-USB for boards that use it. See the Pico SDK installation instructions on how to set up the build environment.

```sh
git clone --recurse-submodules https://github.com/PicoPlus-devel/pico-ngpPlus.git
cd pico-ngpPlus
./bld.sh -c 1        # Pimoroni Pico DV Demo Base, RP2040
./bld.sh -c 8 -2     # Fruit Jam, RP2350
./bld.sh -h          # all options and boards
./buildAll.sh        # all released configurations
```

The resulting `.uf2` file is placed in the `releases/` folder. Copy it to the board when it is in bootloader mode.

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

The changes to the emulation core, the video and sound, the board glue, the graphical menu with its splash picture and tune, the drawings, the metadata tools, the host program and the documentation were developed by Frank Hoedemakers with the help of [Anthropic Claude](https://www.anthropic.com/claude) (Opus 5.6).
