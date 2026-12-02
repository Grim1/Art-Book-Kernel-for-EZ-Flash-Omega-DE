#ifndef UI_BROWSER_H
#define UI_BROWSER_H

#include <gba_base.h>

//"Art Book" SD card browser: game list on the left, cover and info on the right.

//Covers: /SYSTEM/COVERS/<GAMECODE>.cov, made by the PC tool.
//  0x00  'C','O','V','1'
//  0x04  u16 width  (max UI_COVER_MAX_W)
//  0x06  u16 height (max UI_COVER_MAX_H)
//  0x08  8 reserved bytes
//  0x10  width*height BGR555 pixels, row by row from the top
#define COVERS_FOLDER     "/SYSTEM/COVERS"
#define UI_COVER_MAX_W    104
#define UI_COVER_MAX_H    96

//Mark the screen as needing a full redraw (call when entering the SD list).
void UI_browser_reset(void);
//Draw what changed since the last call.
void UI_browser_update(u32 show_offset, u32 file_select);
//Call once per main-loop pass: loads the cover once the selection rests, updates the clock.
void UI_browser_idle(u32 show_offset, u32 file_select);

#endif
