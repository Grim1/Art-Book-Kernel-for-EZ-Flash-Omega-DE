#ifndef SOFTPATCH_H
#define SOFTPATCH_H

#include "ff.h"

enum { SP_NONE, SP_IPS, SP_UPS };

//Patch file (<game>.ips or <game>.ups) for a game in the current folder.
u32 SP_find(const TCHAR *gamefilename, TCHAR *out);
//Applies the game's patch to the ROM in PSRAM. *romsize becomes the patched size.
//Returns 0 if there was no patch, 1 if it was applied, 2 on error (already shown).
u32 SP_apply(const TCHAR *dir, const TCHAR *gamefilename, u32 *romsize);
//Finds the add-on patch places (reset, save state, sleep, cheats) in the ROM in PSRAM.
void SP_scan_addons(u32 romsize, BYTE savemode);

#endif
