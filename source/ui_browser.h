#ifndef UI_BROWSER_H
#define UI_BROWSER_H

#include <gba_base.h>

//Palette shared by all the new screens
#define C_BG          RGB(3,3,5)

#define C_PANEL       RGB(5,5,8)

#define C_HEADER      RGB(1,1,2)

#define C_LINE        RGB(9,9,13)

#define C_ACCENT      RGB(31,19,6)

#define C_TEXT        RGB(27,27,28)

#define C_DIM         RGB(14,14,17)

#define C_SEL_BG      RGB(9,10,16)

#define C_SEL_TEXT    RGB(31,31,31)

#define C_SHADOW      RGB(0,0,1)

#define C_FAV         RGB(31,26,4)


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
enum { UI_PICK_NONE, UI_PICK_FAV, UI_PICK_RECENT, UI_PICK_NOR, UI_PICK_SET, UI_PICK_DELETE,
       UI_PICK_GROUPS, UI_PICK_RANDOM, UI_PICK_STATS };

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
//List of groups (genres, years) shown as folders with a game count. Returns the chosen
//index, 0xBB for B, UI_GROUPS_SWITCH for SELECT or UI_GROUPS_RESCAN for START.
#define UI_GROUPS_SWITCH  0xBC
#define UI_GROUPS_RESCAN  0xBD
u32 UI_show_groups(const char *title, const char *names, u32 stride, const u16 *counts, u32 count, u32 start);

//Library index (ui_library.c): every .gba on the card with its year and genre.
#define LIBRARY_FILE      "/SYSTEM/LIBRARY.BIN"
typedef struct {
	char path[224];
	char genre[24];
	char code[4];       //game code, or zeros
	u16 year;           //0 = unknown
	u16 pad;
} LIB_REC;
u32 LIB_build(void);
u32 LIB_count(void);                   //builds the index if there is none
u32 LIB_read(u32 index, LIB_REC *rec);
u32 LIB_each(u32 (*fn)(const LIB_REC *r, void *arg), void *arg);
//Genre / year view. Returns UI_PLAY_PATH with UI_launch_path set, or 0xBB.
u32 UI_browse_groups(void);
//Random game from the library. Returns UI_PLAY_PATH with UI_launch_path set, or 0xBB.
u32 UI_random_game(void);
//Play time and launch totals, most played games.
void UI_stats(void);

//Per-game data (rating, launches, play time, last played).
#define GAMEDATA_FILE     "/SYSTEM/GAMEDATA.BIN"
//Record a launch of dir/name (last played, launch count).
void UI_note_launch(const char *dir, const char *name);
//Launch options kept per game when "Remember launch" is on: the launch-menu line used
//last time (0 = clean boot, 1 = with add-ons), or 0xFF if there is none.
u32 UI_launch_get(const char *dir, const char *name);
//The line stored by the next UI_note_launch.
void UI_launch_set_next(u32 line);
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

//Drawing helpers for the other screens: the browser's palette, fonts and header.
void UI_fill(int x, int y, int w, int h, u16 c);
u32 UI_text(const char *str, int x, int y, u32 maxpx, u16 c);
u32 UI_wrap(const char *str, int x, int y, u32 maxpx, u32 maxlines, u32 lineh, u16 c);
//Header bar with the title and clock; call UI_clock_update every other frame after.
void UI_header(const char *title);
void UI_clock_update(void);

//Pop-ups: a box in the middle of the screen with a title, `lines` lines of text and
//a button hint strip. UI_dialog_ask waits for A (1) or B (0).
void UI_dialog(const char *title, u32 lines);
void UI_dialog_line(u32 line, const char *text, u16 color);
u32 UI_dialog_wrap(u32 line, const char *text, u32 maxlines, u16 color);
void UI_dialog_hint(const char *hint);
u32 UI_dialog_ask(void);
//Bar along the bottom of the screen: a message, or a label with a progress bar.
void UI_status(const char *text, u16 color);
void UI_progress(const char *label, u32 done, u32 total);
//Full screen message (loading a game).
void UI_loading(const char *text);

#define C_GOOD        RGB(8,26,10)
#define C_BAD         RGB(31,8,6)

#endif
