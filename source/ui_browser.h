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

//Favorites: one full path per line.
#define FAVORITES_FILE    "/SYSTEM/FAVORITES.TXT"
#define UI_MAX_FAV        200

//play_re value for SD_list_MENU: launch UI_launch_path (a favorite).
#define UI_PLAY_PATH      0xFE
extern char UI_launch_path[512];

//Start menu choices
enum { UI_PICK_NONE, UI_PICK_FAV, UI_PICK_RECENT, UI_PICK_NOR, UI_PICK_SET, UI_PICK_DELETE };

//0: the list shows the SD card, 1: the games in NOR flash.
void UI_browser_mode(u32 nor);
//Mark the screen as needing a full redraw (call when entering the SD list).
void UI_browser_reset(void);
//Draw what changed since the last call.
void UI_browser_update(u32 show_offset, u32 file_select);
//Call once per main-loop pass: loads the cover once the selection rests, updates the clock.
void UI_browser_idle(u32 show_offset, u32 file_select);

//Move to the previous (dir<0) or next letter group.
void UI_jump_letter(u32 *show_offset, u32 *file_select, int dir);
//Add or remove the selected file from the favorites.
void UI_fav_toggle(u32 show_offset, u32 file_select);
//Start menu. Returns a UI_PICK_* value.
u32 UI_start_menu(u32 show_offset, u32 file_select);
//Full-screen list of paths (recently played). Returns the chosen index, or 0xBB for B.
u32 UI_show_list(const char *title, const char *paths, u32 stride, u32 count);
//Favorites list. Returns UI_PLAY_PATH with UI_launch_path set, or 0xBB for B.
u32 UI_show_favorites(void);

//Per-game data (rating, launches, play time, last played).
#define GAMEDATA_FILE     "/SYSTEM/GAMEDATA.BIN"
//Record a launch of dir/name (last played, launch count).
void UI_note_launch(const char *dir, const char *name);
//Details page for the selected file. Returns 1 to play it, 0 to go back.
//show_offset/file_select follow the game shown when it closes.
u32 UI_details(u32 *show_offset, u32 *file_select);

//Play time: a game's start is kept in SESSION_FILE; the next kernel start adds the
//time since then to that game, unless it is longer than SESSION_MAX_SEC.
#define SESSION_FILE      "/SYSTEM/SESSION.BIN"
#define SESSION_MAX_SEC   (6 * 3600)
//Call once at boot, after the SD card is mounted.
void UI_session_finish(void);

//Launch menu side panel: frame with the game name and button hint, then one row per entry.
void UI_menu_frame(const char *name);
void UI_menu_row(u32 line, const char *label, const char *value, u16 color, u32 selected);

#endif
