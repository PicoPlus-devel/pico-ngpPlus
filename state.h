#pragma once
#include <stddef.h>
#include "frens_display.h"

// PicoDVI on the RP2040: the game has a picture of its own, see main.cpp
#define NGP_OWN_PICTURE (FRENS_VIDEO_PICODVI && !FRENS_VIDEO_FB_RUNTIME)
#if NGP_OWN_PICTURE
// Memory to keep for that picture: 0 when it is there
size_t pictureReserve();
#endif

// For the save state menu of pico_shared: 0 = done, -1 = failed
int Emulator_SaveState(const char *path);
int Emulator_LoadState(const char *path);

// The game's own saves, which it writes into its cartridge: /SAVES/<rom>.ngf
void loadCartridgeSave(const char *rom);
void saveCartridge(const char *rom);
bool menuFitsBesidePicture(); // the settings menu, while the picture of the game stays in memory

// Releases the memory of the changed cartridge pages, after a game
void freeCartridgePages();
