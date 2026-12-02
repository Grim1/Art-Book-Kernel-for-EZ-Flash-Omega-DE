//"Art Book" SD card browser: game list on the left, cover and info on the right.
#include <gba_base.h>
#include <gba_dma.h>
#include <gba_video.h>
#include <gba_input.h>
#include <gba_systemcalls.h>
#include <string.h>
#include <stdio.h>

#include "ez_define.h"
#include "ff.h"
#include "draw.h"
#include "ezkernel.h"
#include "RTC.h"
#include "ui_browser.h"

extern FM_FILE_FS pFilename_buffer[MAX_files];
extern FM_Folder_FS pFolder[MAX_folder];
extern TCHAR currentpath[MAX_path_len];
extern u32 game_total_SD;
extern u32 folder_total;
extern const unsigned char ASC_DATA[];
extern u32 game_total_NOR;
extern char *gl_menu_btn;

//---------------------------------------------------------------------------------
//Layout
#define SCR_W         240
#define SCR_H         160
#define HEADER_H      16
#define LIST_W        122
#define ROW_Y0        18
#define ROW_H         13
#define ROWS          10
#define TEXT_X        14
#define FOOTER_Y      148
#define PANEL_X       (LIST_W + 1)
#define PANEL_W       (SCR_W - PANEL_X)
#define COVER_Y       20
#define COVER_CX      (PANEL_X + PANEL_W / 2)
#define INFO_X        (PANEL_X + 5)
#define INFO_W        (PANEL_W - 8)
#define INFO_Y        119
#define CARD_W        80
#define CARD_H        96
#define COVER_DELAY   4     //main-loop passes (2 frames each) before the cover loads
#define LETTER_TIME   12    //main-loop passes the jump letter stays up

//Palette

//pReadCache use (Clear() only uses the first 480 bytes):
//  0x01000  favorites paths, UI_MAX_FAV x FAV_PATH_LEN
//  0x10000  cover being drawn
//  0x16000  game metadata text
//  0x1A000  library records and genre/year groups (ui_library.c)
#define FAV_BUF       ((char*)(pReadCache + 0x1000))
#define FAV_PATH_LEN  256
#define COVER_BUF     (pReadCache + 0x10000)

char UI_launch_path[512] EWRAM_BSS;
static u32 fav_hash[UI_MAX_FAV] EWRAM_BSS;
static u32 fav_count;
static u32 fav_loaded;

//---------------------------------------------------------------------------------
static u32 ui_valid;
static u32 ui_offset;
static u32 ui_select;
static u32 ui_rest;
static u32 ui_cover_pending;
static u32 ui_clock_tick;
static u32 ui_clock_last = 0xFFFF;
static u32 ui_letter_timer;
static char ui_letter;

//What the list shows: the current folder, or a list of full paths.
static const char *col_base;
static u32 col_stride;
static u32 col_count;
static const char *col_title;
static const u16 *col_counts;  //list shows groups (genres, years) with these game counts
static u32 nor_mode;          //list shows the games in NOR flash

static const u16 card_colors[] = {
	RGB(18,5,6),  RGB(5,10,20), RGB(4,14,9),  RGB(17,10,3),
	RGB(12,6,17), RGB(4,13,15), RGB(16,6,12), RGB(9,11,4),
};

//---------------------------------------------------------------------------------
//Drawing helpers
static volatile u16 fill_src;

static void ui_fill(int x, int y, int w, int h, u16 c)
{
	if(x < 0){ w += x; x = 0; }
	if(y < 0){ h += y; y = 0; }
	if(x + w > SCR_W) w = SCR_W - x;
	if(y + h > SCR_H) h = SCR_H - y;
	if(w <= 0 || h <= 0) return;
	fill_src = c;
	u16 *p = VideoBuffer + y * SCR_W + x;
	for(; h > 0; h--, p += SCR_W)
		DMA3COPY(&fill_src, p, DMA16 | DMA_SRC_FIXED | w);
}

//How many bytes of str fit in maxpx pixels (never splits a double-byte character).
static u32 ui_fit(const char *str, u32 maxpx)
{
	u32 i = 0, w = 0;
	while(str[i]){
		u8 c = str[i];
		if(c < 0x80){
			if(w + 8 > maxpx) break;   //an ASCII glyph is up to 8px wide
			w += 6; i++;
		}
		else{
			if(!str[i+1] || w + 12 > maxpx) break;
			w += 12; i += 2;
		}
	}
	return i;
}

static void ui_text_n(const char *str, u32 n, int x, int y, u16 c)
{
	if(n) DrawHZText12((char*)str, n, x, y, c, 1);
}

//Draw str clipped to maxpx. Returns the number of bytes drawn.
static u32 ui_text(const char *str, int x, int y, u32 maxpx, u16 c)
{
	u32 n = ui_fit(str, maxpx);
	ui_text_n(str, n, x, y, c);
	return n;
}

//Word-wrap str into at most maxlines lines. Adds ".." when it does not all fit.
//Returns the number of lines drawn.
static u32 ui_wrap(const char *str, int x, int y, u32 maxpx, u32 maxlines, u32 lineh, u16 c, u16 shadow)
{
	u32 line;
	for(line = 0; line < maxlines && *str; line++){
		while(*str == ' ') str++;
		u32 len = strlen(str);
		u32 n = ui_fit(str, maxpx);
		if(n < len){
			if(line == maxlines - 1){
				n = ui_fit(str, maxpx - 12);
				while(n && str[n-1] == ' ') n--;
			}
			else{
				u32 k = n;
				while(k && str[k] != ' ') k--;
				if(k) n = k;
			}
		}
		if(shadow != c) ui_text_n(str, n, x + 1, y + 1, shadow);
		ui_text_n(str, n, x, y, c);
		if(n < len && line == maxlines - 1){
			u32 w = 0, i;
			for(i = 0; i < n; i += (((u8)str[i]) < 0x80) ? 1 : 2)
				w += (((u8)str[i]) < 0x80) ? 6 : 12;
			ui_text_n("..", 2, x + w, y, c);
		}
		str += n;
		y += lineh;
	}
	return line;
}

//An ASCII character drawn 3x size.
static void ui_big_char(char ch, int x, int y, u16 c)
{
	u32 row, bit;
	for(row = 0; row < 12; row++){
		u8 bits = ASC_DATA[(u8)ch * 12 + row];
		for(bit = 0; bit < 8; bit++)
			if(bits & (0x80 >> bit)) ui_fill(x + bit * 3, y + row * 3, 3, 3, c);
	}
}

//---------------------------------------------------------------------------------
//Items
static u32 ui_total(void)
{
	if(col_base) return col_count;
	if(nor_mode) return game_total_NOR;
	return folder_total + game_total_SD;
}

static const char *ui_col_path(u32 idx)
{
	return col_base + idx * col_stride;
}

static const char *ui_item_name(u32 idx, u32 *is_folder)
{
	if(col_base && col_counts){
		*is_folder = 1;
		return ui_col_path(idx);
	}
	if(col_base){
		const char *p = strrchr(ui_col_path(idx), '/');
		*is_folder = 0;
		return p ? p + 1 : ui_col_path(idx);
	}
	if(nor_mode){
		*is_folder = 0;
		return pNorFS[idx].filename;
	}
	if(idx < folder_total){
		*is_folder = 1;
		return pFolder[idx].filename;
	}
	*is_folder = 0;
	return pFilename_buffer[idx - folder_total].filename;
}

//Full path of an item.
static void ui_item_path(u32 idx, char *out, u32 outsize)
{
	u32 is_folder;
	if(col_base){
		strncpy(out, ui_col_path(idx), outsize - 1);
		out[outsize - 1] = 0;
		return;
	}
	const char *name = ui_item_name(idx, &is_folder);
	if(nor_mode) snprintf(out, outsize, "NOR:/%s", name);
	else if(!strcmp(currentpath, "/")) snprintf(out, outsize, "/%s", name);
	else snprintf(out, outsize, "%s/%s", currentpath, name);
}

//Name without the extension, for display.
static void ui_display_name(const char *name, u32 is_folder, char *out, u32 outsize)
{
	strncpy(out, name, outsize - 1);
	out[outsize - 1] = 0;
	if(!is_folder){
		char *dot = strrchr(out, '.');
		if(dot && dot != out) *dot = 0;
	}
}

static const char *ui_ext(const char *name)
{
	const char *dot = strrchr(name, '.');
	return dot ? dot + 1 : "";
}

static u32 ui_is_gba(const char *name)
{
	return !strcasecmp(ui_ext(name), "gba");
}

static u32 ui_hash(const char *s)
{
	u32 h = 2166136261u;
	while(*s){
		u8 c = *s++;
		if(c >= 'a' && c <= 'z') c -= 32;    //FAT names are case-insensitive
		h ^= c; h *= 16777619u;
	}
	return h;
}

//Sort letter of an item: A-Z, or '#' for anything else. A "0123 - " prefix is skipped.
static char ui_letter_of(u32 idx)
{
	u32 is_folder;
	const char *s = ui_item_name(idx, &is_folder);
	if(s[0] >= '0' && s[0] <= '9' && s[1] >= '0' && s[1] <= '9' && s[2] >= '0' && s[2] <= '9'){
		const char *p = s;
		while(*p >= '0' && *p <= '9') p++;
		while(*p == ' ' || *p == '-' || *p == '_' || *p == '.') p++;
		if(*p) s = p;
	}
	char c = s[0];
	if(c >= 'a' && c <= 'z') c -= 32;
	return (c >= 'A' && c <= 'Z') ? c : '#';
}

//---------------------------------------------------------------------------------
//Favorites
static u32 fav_read(void)
{
	FIL f;
	u32 n = 0;
	if(f_open(&f, FAVORITES_FILE, FA_READ) != FR_OK) return 0;
	while(n < UI_MAX_FAV){
		char *line = FAV_BUF + n * FAV_PATH_LEN;
		if(!f_gets(line, FAV_PATH_LEN, &f)) break;
		u32 len = strlen(line);
		while(len && (line[len-1] == '\n' || line[len-1] == '\r' || line[len-1] == ' ')) line[--len] = 0;
		if(line[0] == '/') n++;
	}
	f_close(&f);
	return n;
}

static void fav_write(u32 n)
{
	FIL f;
	u32 i;
	if(f_open(&f, FAVORITES_FILE, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return;
	for(i = 0; i < n; i++){
		f_puts(FAV_BUF + i * FAV_PATH_LEN, &f);
		f_puts("\n", &f);
	}
	f_close(&f);
}

static void fav_rehash(u32 n)
{
	u32 i;
	for(i = 0; i < n; i++) fav_hash[i] = ui_hash(FAV_BUF + i * FAV_PATH_LEN);
	fav_count = n;
	fav_loaded = 1;
}

static u32 ui_is_fav(u32 idx)
{
	char path[MAX_path_len + 4];
	u32 i, h;
	if(!fav_loaded) fav_rehash(fav_read());
	if(!fav_count) return 0;
	ui_item_path(idx, path, sizeof(path));
	h = ui_hash(path);
	for(i = 0; i < fav_count; i++)
		if(fav_hash[i] == h) return 1;
	return 0;
}

//Removes path from the favorites if it is there, otherwise adds it.
static void fav_toggle_path(const char *path)
{
	u32 n = fav_read(), i;
	for(i = 0; i < n; i++)
		if(!strcasecmp(FAV_BUF + i * FAV_PATH_LEN, path)) break;
	if(i < n){
		memmove(FAV_BUF + i * FAV_PATH_LEN, FAV_BUF + (i + 1) * FAV_PATH_LEN, (n - i - 1) * FAV_PATH_LEN);
		n--;
	}
	else if(n < UI_MAX_FAV && strlen(path) < FAV_PATH_LEN){
		strcpy(FAV_BUF + n * FAV_PATH_LEN, path);
		n++;
	}
	fav_write(n);
	fav_rehash(n);
}

//---------------------------------------------------------------------------------
//Icons (8x9, drawn left of the name)
static const u8 star_icon[7] = { 0x10, 0x10, 0xFE, 0x7C, 0x38, 0x6C, 0x44 };

static void ui_icon(u32 idx, u32 is_folder, const char *name, int x, int y, u32 selected)
{
	if(is_folder){
		ui_fill(x, y + 2, 3, 1, C_ACCENT);
		ui_fill(x, y + 3, 8, 6, C_ACCENT);
	}
	else if(ui_is_fav(idx)){
		u32 r, b;
		for(r = 0; r < 7; r++)
			for(b = 0; b < 7; b++)
				if(star_icon[r] & (0x80 >> b)) ui_fill(x + b, y + 2 + r, 1, 1, C_FAV);
	}
	else if(ui_is_gba(name)){
		u16 c = selected ? C_ACCENT : C_DIM;
		ui_fill(x + 1, y + 2, 6, 7, c);
		ui_fill(x + 2, y + 3, 4, 3, selected ? C_SEL_BG : C_BG);
	}
	else{
		u16 c = C_DIM;
		ui_fill(x + 1, y + 2, 6, 1, c);
		ui_fill(x + 1, y + 8, 6, 1, c);
		ui_fill(x + 1, y + 2, 1, 7, c);
		ui_fill(x + 6, y + 2, 1, 7, c);
	}
}

//---------------------------------------------------------------------------------
//Left panel
static void ui_draw_row(u32 line, u32 show_offset, u32 file_select)
{
	int y = ROW_Y0 + line * ROW_H;
	u32 idx = show_offset + line;
	u32 selected = (line == file_select);

	ui_fill(0, y, LIST_W - 3, ROW_H, selected ? C_SEL_BG : C_BG);
	if(idx >= ui_total()) return;

	u32 is_folder;
	const char *name = ui_item_name(idx, &is_folder);
	char disp[100];
	ui_display_name(name, is_folder, disp, sizeof(disp));

	if(selected) ui_fill(0, y, 2, ROW_H, C_ACCENT);
	ui_icon(idx, is_folder, name, 4, y + 1, selected);
	ui_text(disp, TEXT_X, y + 1, LIST_W - TEXT_X - 4, selected ? C_SEL_TEXT : (is_folder ? C_TEXT : RGB(22,22,24)));
}

static void ui_draw_rows(u32 show_offset, u32 file_select)
{
	u32 line;
	for(line = 0; line < ROWS; line++)
		ui_draw_row(line, show_offset, file_select);
}

static void ui_draw_footer(u32 show_offset, u32 file_select)
{
	char msg[24];
	ui_fill(0, FOOTER_Y, LIST_W, SCR_H - FOOTER_Y, C_BG);
	u32 total = ui_total();
	sprintf(msg, "%lu / %lu", total ? show_offset + file_select + 1 : 0, total);
	ui_text(msg, 6, FOOTER_Y, LIST_W - 8, C_DIM);
	//scroll position bar
	ui_fill(LIST_W - 2, ROW_Y0, 1, ROWS * ROW_H, C_BG);
	if(total > ROWS){
		int span = ROWS * ROW_H;
		int bar = span * ROWS / total;
		if(bar < 6) bar = 6;
		int pos = (span - bar) * show_offset / (total - ROWS);
		ui_fill(LIST_W - 2, ROW_Y0, 1, span, C_LINE);
		ui_fill(LIST_W - 2, ROW_Y0 + pos, 1, bar, C_DIM);
	}
}

static void ui_draw_letter(void)
{
	int x = (LIST_W - 36) / 2, y = ROW_Y0 + (ROWS * ROW_H - 44) / 2;
	ui_fill(x - 1, y - 1, 38, 46, C_ACCENT);
	ui_fill(x, y, 36, 44, C_HEADER);
	ui_big_char(ui_letter, x + 9, y + 4, C_SEL_TEXT);   //glyphs are 6 columns wide
}

static void ui_draw_header(void)
{
	char title[100];
	ui_fill(0, 0, SCR_W, HEADER_H - 1, C_HEADER);
	ui_fill(0, HEADER_H - 1, SCR_W, 1, C_LINE);
	const char *p = strrchr(currentpath, '/');
	if(col_base) strcpy(title, col_title);
	else if(nor_mode) strcpy(title, "NOR FLASH");
	else if(!p || !p[1]) strcpy(title, "SD CARD");
	else{
		strncpy(title, p + 1, sizeof(title) - 1);
		title[sizeof(title) - 1] = 0;
	}
	ui_fill(4, 4, 2, 7, col_base ? C_FAV : C_ACCENT);
	ui_text(title, 10, 2, 190, C_TEXT);
	ui_clock_last = 0xFFFF;
}

//---------------------------------------------------------------------------------
//Right panel
static void ui_clear_cover(void)
{
	ui_fill(PANEL_X, HEADER_H, PANEL_W, INFO_Y - HEADER_H - 2, C_PANEL);
}

static void ui_frame(int x, int y, int w, int h)
{
	ui_fill(x + 3, y + h, w, 2, C_SHADOW);
	ui_fill(x + w, y + 3, 2, h - 1, C_SHADOW);
	ui_fill(x - 1, y - 1, w + 2, 1, C_LINE);
	ui_fill(x - 1, y + h, w + 2, 1, C_LINE);
	ui_fill(x - 1, y, 1, h, C_LINE);
	ui_fill(x + w, y, 1, h, C_LINE);
}

//Generated card for games without a cover, and for folders.
static void ui_draw_card(const char *disp, const char *name, u32 is_folder, int cx, int top)
{
	int x = cx - CARD_W / 2;
	int y = top;
	char label[8];

	if(is_folder){
		ui_fill(x, y + 6, 30, 6, RGB(24,14,4));
		ui_fill(x, y + 10, CARD_W, CARD_H - 10, RGB(24,14,4));
		ui_fill(x + 3, y + 14, CARD_W - 6, CARD_H - 17, RGB(28,18,6));
		ui_wrap(disp, x + 7, y + 22, CARD_W - 12, 5, 13, RGB(6,3,1), RGB(6,3,1));
		return;
	}

	u16 c = card_colors[ui_hash(name) % (sizeof(card_colors) / sizeof(card_colors[0]))];
	u16 dark = (c >> 1) & RGB(15,15,15);
	ui_frame(x, y, CARD_W, CARD_H);
	ui_fill(x, y, CARD_W, CARD_H, c);
	ui_fill(x, y, CARD_W, 15, dark);
	ui_fill(x, y + CARD_H - 4, CARD_W, 4, C_ACCENT);

	const char *ext = ui_ext(name);
	u32 i;
	for(i = 0; i < sizeof(label) - 1 && ext[i]; i++)
		label[i] = (ext[i] >= 'a' && ext[i] <= 'z') ? ext[i] - 32 : ext[i];
	label[i] = 0;
	ui_text(label, x + 4, y + 2, CARD_W - 8, RGB(31,31,31));
	ui_wrap(disp, x + 5, y + 20, CARD_W - 9, 5, 13, RGB(31,31,31), C_SHADOW);
}

static void ui_draw_info(u32 idx)
{
	char disp[100];
	char msg[MAX_path_len];
	u32 is_folder;

	ui_fill(PANEL_X, INFO_Y - 2, PANEL_W, SCR_H - INFO_Y + 2, C_PANEL);
	if(idx >= ui_total()) return;

	const char *name = ui_item_name(idx, &is_folder);
	ui_display_name(name, is_folder, disp, sizeof(disp));
	ui_wrap(disp, INFO_X, INFO_Y, INFO_W, 2, 13, C_TEXT, C_SHADOW);

	if(is_folder && col_counts)
		sprintf(msg, "%u game%s", col_counts[idx], col_counts[idx] == 1 ? "" : "s");
	else if(is_folder)
		strcpy(msg, "Folder");
	else if(col_base){
		//folder the game is in
		const char *path = ui_col_path(idx);
		u32 len = name - path;
		if(len > 1) len--;
		if(len >= sizeof(msg)) len = sizeof(msg) - 1;
		memcpy(msg, path, len);
		msg[len] = 0;
	}
	else if(nor_mode)
		sprintf(msg, "NOR  %lu MB", (pNorFS[idx].filesize + 0xFFFFF) >> 20);
	else{
		u32 size = pFilename_buffer[idx - folder_total].filesize;
		const char *ext = ui_ext(name);
		if(size >= 0x100000)
			sprintf(msg, "%.4s  %lu MB", ext, size >> 20);
		else
			sprintf(msg, "%.4s  %lu KB", ext, (size + 1023) >> 10);
		char *p;
		for(p = msg; *p && *p != ' '; p++)
			if(*p >= 'a' && *p <= 'z') *p -= 32;
	}
	ui_text(msg, INFO_X, INFO_Y + 28, INFO_W, C_DIM);
}

//Reads the 4-letter game code from a GBA ROM header. Returns 0 if there is none.
static u32 ui_game_code(const char *path, char code[5])
{
	FIL f;
	UINT br;
	u32 i;
	if(f_open(&f, path, FA_READ) != FR_OK) return 0;
	f_lseek(&f, 0xAC);
	if(f_read(&f, code, 4, &br) != FR_OK) br = 0;
	f_close(&f);
	if(br != 4) return 0;
	code[4] = 0;
	for(i = 0; i < 4; i++){
		char c = code[i];
		if(!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) return 0;
	}
	return 1;
}

static u32 ui_load_cover(const char *code, u32 *w, u32 *h)
{
	FIL f;
	UINT br;
	char path[40];
	sprintf(path, COVERS_FOLDER "/%s.cov", code);
	if(f_open(&f, path, FA_READ) != FR_OK) return 0;
	u32 ok = 0;
	if(f_read(&f, COVER_BUF, 16, &br) == FR_OK && br == 16 && !memcmp(COVER_BUF, "COV1", 4)){
		*w = COVER_BUF[4] | (COVER_BUF[5] << 8);
		*h = COVER_BUF[6] | (COVER_BUF[7] << 8);
		u32 bytes = *w * *h * 2;
		if(*w && *h && *w <= UI_COVER_MAX_W && *h <= UI_COVER_MAX_H &&
		   f_read(&f, COVER_BUF + 16, bytes, &br) == FR_OK && br == bytes)
			ok = 1;
	}
	f_close(&f);
	return ok;
}

//The kernel's own 120x80 screenshots: /SYSTEM/IMGS/<c0>/<c1>/<CODE>.bmp
static u32 ui_load_screenshot(const char *code)
{
	FIL f;
	UINT br;
	char path[40];
	sprintf(path, IMGS_FOLDER "/%c/%c/%s.bmp", code[0], code[1], code);
	if(f_open(&f, path, FA_READ) != FR_OK) return 0;
	u32 ok = (f_read(&f, COVER_BUF, 0x4B38, &br) == FR_OK && br == 0x4B38);
	f_close(&f);
	return ok;
}

static void ui_cover_code(const char *code, const char *disp, const char *name, int cx, int top);

//Draws the cover (or screenshot, or generated card) centered on cx, in the
//UI_COVER_MAX_W x UI_COVER_MAX_H box starting at top. Returns 1 if a game code was found.
static u32 ui_show_cover_at(u32 idx, int cx, int top, char code[5])
{
	u32 is_folder;
	char disp[100];
	char path[MAX_path_len + 4];

	code[0] = 0;
	if(idx >= ui_total()) return 0;
	const char *name = ui_item_name(idx, &is_folder);
	ui_display_name(name, is_folder, disp, sizeof(disp));
	ui_item_path(idx, path, sizeof(path));

	u32 have_code;
	if(nor_mode){
		u32 i;
		memcpy(code, pNorFS[idx].gamename + 12, 4);
		code[4] = 0;
		have_code = 1;
		for(i = 0; i < 4; i++)
			if(!((code[i] >= 'A' && code[i] <= 'Z') || (code[i] >= '0' && code[i] <= '9'))) have_code = 0;
	}
	else have_code = !is_folder && ui_is_gba(name) && ui_game_code(path, code);
	if(have_code){
		ui_cover_code(code, disp, name, cx, top);
		return 1;
	}
	code[0] = 0;
	ui_draw_card(disp, name, is_folder, cx, top);
	return 0;
}

//Cover, screenshot or generated card for a game code.
static void ui_cover_code(const char *code, const char *disp, const char *name, int cx, int top)
{
	u32 w, h;
	{
		if(ui_load_cover(code, &w, &h)){
			int x = cx - w / 2;
			int y = top + (UI_COVER_MAX_H - h) / 2;
			ui_frame(x, y, w, h);
			DrawPic((u16*)(COVER_BUF + 16), x, y, w, h, 0, 0, 1);
			return;
		}
		if(ui_load_screenshot(code)){
			//crop the 120x80 shot to 104 wide
			u16 *src = (u16*)(COVER_BUF + 0x36) + 8;
			int x = cx - 52;
			int y = top + 8;
			u32 row;
			ui_frame(x, y, 104, 80);
			for(row = 0; row < 80; row++)
				dmaCopy(src + row * 120, VideoBuffer + (y + row) * SCR_W + x, 104 * 2);
			return;
		}
		ui_draw_card(disp, name, 0, cx, top);
	}
}

static void ui_show_cover(u32 idx)
{
	char code[5];
	ui_clear_cover();
	ui_show_cover_at(idx, COVER_CX, COVER_Y, code);
}

//---------------------------------------------------------------------------------
static void ui_draw_clock(void)
{
	u8 dt[3];
	char msg[8];
	rtc_enable();
	rtc_gettime(dt);
	rtc_disenable();
	u32 hh = UNBCD(dt[0] & 0x3F);
	u32 mm = UNBCD(dt[1] & 0x7F);
	if(hh > 23) hh = 0;
	if(mm > 59) mm = 0;
	u32 now = hh * 60 + mm;
	if(now == ui_clock_last) return;
	ui_clock_last = now;
	sprintf(msg, "%02lu:%02lu", hh, mm);
	ui_fill(SCR_W - 36, 0, 36, HEADER_H - 1, C_HEADER);
	ui_text(msg, SCR_W - 34, 2, 34, C_DIM);
}

//---------------------------------------------------------------------------------
void UI_browser_mode(u32 nor)
{
	if(nor != nor_mode){
		nor_mode = nor;
		ui_valid = 0;
	}
}

void UI_browser_reset(void)
{
	ui_valid = 0;
	ui_letter_timer = 0;
}

void UI_browser_update(u32 show_offset, u32 file_select)
{
	u32 moved = 0;

	if(!ui_valid){
		ui_fill(0, HEADER_H, LIST_W, SCR_H - HEADER_H, C_BG);
		ui_fill(LIST_W, HEADER_H, 1, SCR_H - HEADER_H, C_LINE);
		ui_fill(PANEL_X, HEADER_H, PANEL_W, SCR_H - HEADER_H, C_PANEL);
		ui_draw_header();
		ui_draw_rows(show_offset, file_select);
		if(ui_total() == 0)
			ui_text(col_base ? "Nothing here yet" : "No files here", 8, ROW_Y0 + 2, LIST_W - 10, C_DIM);
		moved = 1;
	}
	else if(show_offset != ui_offset){
		ui_draw_rows(show_offset, file_select);
		moved = 1;
	}
	else if(file_select != ui_select){
		if(ui_select < ROWS) ui_draw_row(ui_select, show_offset, file_select);
		ui_draw_row(file_select, show_offset, file_select);
		moved = 1;
	}

	if(moved){
		if(ui_total()) ui_draw_footer(show_offset, file_select);
		if(!ui_valid || show_offset + file_select != ui_offset + ui_select){
			ui_clear_cover();
			ui_draw_info(show_offset + file_select);
			ui_cover_pending = 1;
			ui_rest = 0;
		}
	}
	if(ui_letter_timer) ui_draw_letter();
	ui_valid = 1;
	ui_offset = show_offset;
	ui_select = file_select;
}

void UI_browser_idle(u32 show_offset, u32 file_select)
{
	if(ui_letter_timer && --ui_letter_timer == 0)
		ui_draw_rows(show_offset, file_select);
	if(ui_cover_pending && ++ui_rest >= COVER_DELAY){
		ui_cover_pending = 0;
		ui_show_cover(show_offset + file_select);
	}
	if(ui_clock_tick-- == 0 || ui_clock_last == 0xFFFF){
		ui_clock_tick = 30;
		ui_draw_clock();
	}
}

//---------------------------------------------------------------------------------
static void ui_set_index(u32 idx, u32 *show_offset, u32 *file_select)
{
	u32 total = ui_total();
	u32 off = idx;
	if(total > ROWS && off > total - ROWS) off = total - ROWS;
	if(total <= ROWS) off = 0;
	*show_offset = off;
	*file_select = idx - off;
}

void UI_jump_letter(u32 *show_offset, u32 *file_select, int dir)
{
	u32 total = ui_total();
	u32 idx = *show_offset + *file_select;
	if(total < 2 || idx >= total) return;
	char cur = ui_letter_of(idx);

	if(dir > 0){
		while(idx + 1 < total && ui_letter_of(idx + 1) == cur) idx++;
		if(idx + 1 >= total) return;      //already in the last group
		idx++;
	}
	else{
		//to the start of this group, or of the previous one if already there
		if(idx && ui_letter_of(idx - 1) == cur){
			while(idx && ui_letter_of(idx - 1) == cur) idx--;
		}
		else if(idx){
			idx--;
			cur = ui_letter_of(idx);
			while(idx && ui_letter_of(idx - 1) == cur) idx--;
		}
	}
	ui_letter = ui_letter_of(idx);
	ui_letter_timer = LETTER_TIME;
	ui_set_index(idx, show_offset, file_select);
}

void UI_fav_toggle(u32 show_offset, u32 file_select)
{
	char path[MAX_path_len + 4];
	u32 is_folder;
	u32 idx = show_offset + file_select;
	if(idx >= ui_total()) return;
	ui_item_name(idx, &is_folder);
	if(is_folder) return;
	ui_item_path(idx, path, sizeof(path));
	fav_toggle_path(path);
	if(file_select < ROWS) ui_draw_row(file_select, show_offset, file_select);
}

//---------------------------------------------------------------------------------
//Start menu, drawn over the right panel.
u32 UI_start_menu(u32 show_offset, u32 file_select)
{
	static const char *items[] = { "Genre & year", "Favorites", "Recently played", "Random game",
	                               "Play stats", "NOR flash games", "Settings", "Delete file" };
	static const u8 picks[] = { UI_PICK_GROUPS, UI_PICK_FAV, UI_PICK_RECENT, UI_PICK_RANDOM,
	                            UI_PICK_STATS, UI_PICK_NOR, UI_PICK_SET, UI_PICK_DELETE };
	u32 is_folder = 1;
	u32 idx = show_offset + file_select;
	if(idx < ui_total()) ui_item_name(idx, &is_folder);
	u32 count = is_folder ? 7 : 8;        //"Delete file" only when a file is selected
	u32 sel = 0, redraw = 1, i;

	ui_fill(PANEL_X, HEADER_H, PANEL_W, SCR_H - HEADER_H, C_PANEL);
	ui_fill(PANEL_X + 4, HEADER_H + 4, 2, 7, C_ACCENT);
	ui_text("MENU", PANEL_X + 10, HEADER_H + 2, PANEL_W - 12, C_DIM);
	while(1){
		if(redraw){
			for(i = 0; i < count; i++){
				int y = HEADER_H + 19 + i * 14;
				u16 tc = (i == 7) ? RGB(31,12,10) : (i == sel ? C_SEL_TEXT : C_TEXT);
				ui_fill(PANEL_X + 2, y - 1, PANEL_W - 4, 14, i == sel ? C_SEL_BG : C_PANEL);
				if(i == sel) ui_fill(PANEL_X + 2, y - 1, 2, 14, C_ACCENT);
				ui_text(items[i], PANEL_X + 9, y, PANEL_W - 12, tc);
			}
			redraw = 0;
		}
		VBlankIntrWait();
		scanKeys();
		u16 down = keysDown();
		u16 rep = keysDownRepeat();
		if(rep & KEY_DOWN){ sel = (sel + 1) % count; redraw = 1; }
		else if(rep & KEY_UP){ sel = (sel + count - 1) % count; redraw = 1; }
		else if(down & KEY_A) return picks[sel];
		else if(down & (KEY_B | KEY_START)) return UI_PICK_NONE;
	}
}

//---------------------------------------------------------------------------------
//Full-screen list of paths, same look as the browser.
//mode: 0 paths, 1 favorites (SELECT removes), 2 groups (SELECT/START return a code)
static u32 ui_run_list(const char *title, const char *paths, u32 stride, u32 count, u32 mode, u32 start)
{
	u32 off = 0, sel = 0;
	u32 total;
	u32 result = 0xBB;
	u32 is_fav = (mode == 1);

	col_base = paths;
	col_stride = stride;
	col_count = count;
	col_title = title;
	if(start < count) ui_set_index(start, &off, &sel);
	ui_valid = 0;
	ui_letter_timer = 0;
	setRepeat(10, 3);
	while(1){
		total = col_count;
		UI_browser_update(off, sel);
		VBlankIntrWait();
		VBlankIntrWait();
		UI_browser_idle(off, sel);
		scanKeys();
		u16 down = keysDown();
		u16 rep = keysDownRepeat();
		u32 idx = off + sel;
		if(rep & KEY_DOWN){
			if(idx + 1 < total){ if(sel < ROWS - 1) sel++; else off++; }
		}
		else if(rep & KEY_UP){
			if(sel) sel--; else if(off) off--;
		}
		else if(rep & KEY_RIGHT){
			if(total){ idx = (idx + ROWS < total) ? idx + ROWS : total - 1; ui_set_index(idx, &off, &sel); }
		}
		else if(rep & KEY_LEFT){
			idx = (idx > ROWS) ? idx - ROWS : 0; ui_set_index(idx, &off, &sel);
		}
		else if((down & KEY_A) && total){
			result = idx;
			break;
		}
		else if(down & KEY_B)
			break;
		else if(mode == 2 && (down & (KEY_SELECT | KEY_START))){
			result = (down & KEY_SELECT) ? UI_GROUPS_SWITCH : UI_GROUPS_RESCAN;
			break;
		}
		else if((down & KEY_SELECT) && is_fav && total){
			//remove from the favorites
			fav_toggle_path(ui_col_path(idx));
			col_count = fav_read();
			if(off + sel >= col_count && (off + sel)) { if(sel) sel--; else off--; }
			if(off && off + ROWS > col_count) off = (col_count > ROWS) ? col_count - ROWS : 0;
			ui_valid = 0;
		}
	}
	col_base = 0;
	col_counts = 0;
	ui_valid = 0;
	setRepeat(5, 1);
	return result;
}

u32 UI_show_list(const char *title, const char *paths, u32 stride, u32 count)
{
	return ui_run_list(title, paths, stride, count, 0, 0);
}

u32 UI_show_groups(const char *title, const char *names, u32 stride, const u16 *counts, u32 count, u32 start)
{
	col_counts = counts;
	return ui_run_list(title, names, stride, count, 2, start);
}

u32 UI_show_favorites(void)
{
	u32 n = fav_read();
	fav_rehash(n);
	u32 r = ui_run_list("Favorites", FAV_BUF, FAV_PATH_LEN, n, 1, 0);
	if(r == 0xBB) return 0xBB;
	strncpy(UI_launch_path, FAV_BUF + r * FAV_PATH_LEN, sizeof(UI_launch_path) - 1);
	UI_launch_path[sizeof(UI_launch_path) - 1] = 0;
	return UI_PLAY_PATH;
}

//---------------------------------------------------------------------------------
//Per-game data the cart keeps: rating, launches, play time, last played.
//GAMEDATA_FILE holds GAME_REC records; key is the game code, or '#' and a hash
//of the file name for ROMs without one.
#define GD_LAUNCH_SET  0x80   //flags: bit 7 = launch line remembered, bits 0-1 = the line
typedef struct {
	char key[8];
	u8 rating;          //0-5 stars
	u8 flags;
	u16 launches;
	u32 play_sec;
	u32 last_played;    //FAT date/time
	u32 reserved;
} GAME_REC;

extern DWORD get_fattime(void);

static void gd_key(const char *path, const char *code, char key[8])
{
	char tmp[12];
	memset(key, 0, 8);
	if(code && code[0]){
		memcpy(key, code, 4);
		return;
	}
	const char *b = strrchr(path, '/');
	sprintf(tmp, "#%07lX", ui_hash(b ? b + 1 : path) & 0xFFFFFFF);
	memcpy(key, tmp, 8);
}

//Finds key. Returns the record number, or -1 (rec is then cleared for a new record).
static int gd_find(const char key[8], GAME_REC *rec)
{
	FIL f;
	UINT br;
	GAME_REC buf[16];
	int n = 0, i;
	memset(rec, 0, sizeof(*rec));
	memcpy(rec->key, key, 8);
	if(f_open(&f, GAMEDATA_FILE, FA_READ) != FR_OK) return -1;
	while(f_read(&f, buf, sizeof(buf), &br) == FR_OK && br >= sizeof(GAME_REC)){
		for(i = 0; i < (int)(br / sizeof(GAME_REC)); i++, n++){
			if(!memcmp(buf[i].key, key, 8)){
				*rec = buf[i];
				f_close(&f);
				return n;
			}
		}
	}
	f_close(&f);
	return -1;
}

//Writes rec at its record number, or appends it (index -1). Returns its record number.
static int gd_save(const GAME_REC *rec, int index)
{
	FIL f;
	UINT bw;
	if(f_open(&f, GAMEDATA_FILE, FA_READ | FA_WRITE | FA_OPEN_ALWAYS) != FR_OK) return index;
	if(index < 0) index = f_size(&f) / sizeof(GAME_REC);
	f_lseek(&f, index * sizeof(GAME_REC));
	f_write(&f, rec, sizeof(GAME_REC), &bw);
	f_close(&f);
	return index;
}

//---------------------------------------------------------------------------------
//Play time. Starting a game writes SESSION_FILE (game key + start time). The next
//time the kernel starts - after the in-game menu hotkey, or after switching off and
//on again to store the save - the time since then is added to the game's play time.
//Sessions longer than SESSION_MAX_SEC are dropped: the cart was probably left off.
typedef struct {
	char magic[4];      //"PLAY"
	char key[8];
	u32 start;          //FAT date/time
} SESSION_REC;

//FAT date/time to seconds since 1980-01-01. Returns 0 for an invalid date.
static u32 fat_to_sec(u32 ts)
{
	static const u16 days_before[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
	u32 d = ts >> 16, t = ts & 0xFFFF;
	u32 year = d >> 9, month = (d >> 5) & 15, day = d & 31;
	if(month < 1 || month > 12 || day < 1) return 0;
	u32 days = year * 365 + (year + 3) / 4 + days_before[month - 1] + day - 1;
	if(month > 2 && (year & 3) == 0) days++;          //1980 + year is a leap year
	return days * 86400 + (t >> 11) * 3600 + ((t >> 5) & 63) * 60 + (t & 31) * 2;
}

static void session_start(const char key[8])
{
	FIL f;
	UINT bw;
	SESSION_REC s;
	memcpy(s.magic, "PLAY", 4);
	memcpy(s.key, key, 8);
	s.start = get_fattime();
	if(f_open(&f, SESSION_FILE, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return;
	f_write(&f, &s, sizeof(s), &bw);
	f_close(&f);
}

void UI_session_finish(void)
{
	FIL f;
	UINT br = 0;
	SESSION_REC s;
	GAME_REC rec;
	if(f_open(&f, SESSION_FILE, FA_READ) != FR_OK) return;
	f_read(&f, &s, sizeof(s), &br);
	f_close(&f);
	f_unlink(SESSION_FILE);
	if(br != sizeof(s) || memcmp(s.magic, "PLAY", 4)) return;

	u32 start = fat_to_sec(s.start);
	u32 now = fat_to_sec(get_fattime());
	if(!start || now <= start || now - start > SESSION_MAX_SEC) return;
	int idx = gd_find(s.key, &rec);
	rec.play_sec += now - start;
	gd_save(&rec, idx);
}

static u32 ui_next_line = 0xFF;

void UI_launch_set_next(u32 line) { ui_next_line = line; }

//Record of dir/name; returns its record number or -1, and the key in key.
static int gd_find_file(const char *dir, const char *name, GAME_REC *rec, char key[8])
{
	char path[MAX_path_len + 4];
	char code[5];
	if(!strcmp(dir, "/")) snprintf(path, sizeof(path), "/%s", name);
	else snprintf(path, sizeof(path), "%s/%s", dir, name);
	if(!ui_is_gba(path) || !ui_game_code(path, code)) code[0] = 0;
	gd_key(path, code, key);
	return gd_find(key, rec);
}

u32 UI_launch_get(const char *dir, const char *name)
{
	GAME_REC rec;
	char key[8];
	gd_find_file(dir, name, &rec, key);
	return (rec.flags & GD_LAUNCH_SET) ? (rec.flags & 3) : 0xFF;
}

void UI_note_launch(const char *dir, const char *name)
{
	char key[8];
	GAME_REC rec;
	int idx = gd_find_file(dir, name, &rec, key);
	if(ui_next_line != 0xFF){
		rec.flags = (rec.flags & ~(GD_LAUNCH_SET | 3)) | GD_LAUNCH_SET | (ui_next_line & 3);
		ui_next_line = 0xFF;
	}
	if(rec.launches < 0xFFFF) rec.launches++;
	rec.last_played = get_fattime();
	gd_save(&rec, idx);
	session_start(key);
}

//---------------------------------------------------------------------------------
//Details page
#define D_COVER_CX    58
#define D_TOP         20
#define D_RX          118
#define D_RW          (SCR_W - D_RX - 4)
#define D_FOOTER_Y    147
#define META_BUF      ((char*)(pReadCache + 0x16000))
#define META_SIZE     0x1000

static const char *m_title, *m_year, *m_genre, *m_dev, *m_pub, *m_desc;

static void meta_load(const char *code)
{
	FIL f;
	UINT br = 0;
	char path[40];
	char *p;
	m_title = m_year = m_genre = m_dev = m_pub = m_desc = 0;
	if(!code[0]) return;
	sprintf(path, "/SYSTEM/META/%s.txt", code);
	if(f_open(&f, path, FA_READ) != FR_OK) return;
	f_read(&f, META_BUF, META_SIZE - 1, &br);
	f_close(&f);
	META_BUF[br] = 0;
	for(p = META_BUF; *p; ){
		char *line = p;
		while(*p && *p != '\n') p++;
		if(*p) *p++ = 0;
		u32 len = strlen(line);
		if(len && line[len-1] == '\r') line[len-1] = 0;
		char *eq = strchr(line, '=');
		if(!eq || !eq[1]) continue;
		*eq = 0;
		const char *v = eq + 1;
		if(!strcmp(line, "title")) m_title = v;
		else if(!strcmp(line, "year")) m_year = v;
		else if(!strcmp(line, "genre")) m_genre = v;
		else if(!strcmp(line, "dev")) m_dev = v;
		else if(!strcmp(line, "pub")) m_pub = v;
		else if(!strcmp(line, "desc")) m_desc = v;
	}
}

static void fmt_date(u32 ts, char *out)
{
	u32 d = ts >> 16;
	sprintf(out, "%04lu-%02lu-%02lu", (d >> 9) + 1980, (d >> 5) & 15, d & 31);
}

static void ui_star(int x, int y, u16 c)
{
	u32 r, b;
	for(r = 0; r < 7; r++)
		for(b = 0; b < 7; b++)
			if(star_icon[r] & (0x80 >> b)) ui_fill(x + b * 2, y + r * 2, 2, 2, c);
}

static void ui_details_stars(u32 rating)
{
	u32 i;
	ui_fill(D_RX, 88, D_RW, 15, C_BG);
	for(i = 0; i < 5; i++)
		ui_star(D_RX + i * 17, 89, i < rating ? C_FAV : C_LINE);
}

static void ui_details_fav(u32 idx)
{
	ui_fill(4, 134, D_RX - 8, 12, C_BG);
	if(ui_is_fav(idx)){
		ui_star(8, 135, C_FAV);
		ui_text("Favorite", 26, 134, 80, C_FAV);
	}
}

static void ui_details_row(int y, const char *label, const char *value)
{
	ui_text(label, D_RX, y, 44, C_DIM);
	ui_text(value, D_RX + 44, y, D_RW - 44, C_TEXT);
}

static void ui_details_right(u32 idx, const GAME_REC *rec, u32 about)
{
	static FILINFO fno EWRAM_BSS;
	char disp[100], msg[40], sav[MAX_path_len];
	u32 is_folder;
	const char *name = ui_item_name(idx, &is_folder);

	ui_fill(D_RX - 2, HEADER_H, SCR_W - D_RX + 2, D_FOOTER_Y - HEADER_H, C_BG);
	if(about && m_desc){
		ui_wrap(m_desc, D_RX, D_TOP, D_RW, 10, 12, C_TEXT, C_TEXT);
		return;
	}
	ui_display_name(name, 0, disp, sizeof(disp));
	int y = D_TOP + ui_wrap(m_title ? m_title : disp, D_RX, D_TOP, D_RW, 3, 13, C_SEL_TEXT, C_SHADOW) * 13 + 3;

	msg[0] = 0;
	if(m_year) strncat(msg, m_year, 4);
	if(m_genre){
		if(msg[0]) strcat(msg, "  ");
		strncat(msg, m_genre, sizeof(msg) - strlen(msg) - 1);
	}
	if(msg[0]){ ui_text(msg, D_RX, y, D_RW, C_ACCENT); y += 13; }
	if(m_dev || m_pub) ui_wrap(m_dev ? m_dev : m_pub, D_RX, y, D_RW, (y < 60) ? 2 : 1, 12, C_DIM, C_DIM);

	ui_details_stars(rec->rating);

	if(rec->play_sec){
		u32 h = rec->play_sec / 3600, m = (rec->play_sec / 60) % 60;
		sprintf(msg, "%luh %02lum", h, m);
	}
	else if(rec->launches) sprintf(msg, "%u time%s", rec->launches, rec->launches == 1 ? "" : "s");
	else strcpy(msg, "Never");
	ui_details_row(108, "Played", msg);

	if(rec->last_played) fmt_date(rec->last_played, msg);
	else strcpy(msg, "-");
	ui_details_row(121, "Last", msg);

	//save file: /SYSTEM/SAVER/<name>.sav
	snprintf(sav, sizeof(sav), SAVER_FOLDER "/%s", name);
	char *dot = strrchr(sav, '.');
	if(dot && dot > strrchr(sav, '/')) strcpy(dot, ".sav");
	else strncat(sav, ".sav", sizeof(sav) - strlen(sav) - 1);
	if(f_stat(sav, &fno) == FR_OK) fmt_date((u32)fno.fdate << 16, msg);
	else strcpy(msg, "None");
	ui_details_row(134, "Save", msg);
}

static void ui_details_draw(u32 idx, GAME_REC *rec, int *rec_index, u32 about)
{
	char code[5], key[8], path[MAX_path_len + 4], msg[40];
	u32 is_folder;
	const char *name = ui_item_name(idx, &is_folder);

	ui_fill(0, HEADER_H, SCR_W, D_FOOTER_Y - HEADER_H, C_BG);
	ui_show_cover_at(idx, D_COVER_CX, D_TOP, code);
	ui_item_path(idx, path, sizeof(path));
	gd_key(path, code, key);
	*rec_index = gd_find(key, rec);
	meta_load(code);

	u32 size = pFilename_buffer[idx - folder_total].filesize;
	if(size >= 0x100000) sprintf(msg, "%.4s  %lu MB", code[0] ? code : ui_ext(name), size >> 20);
	else sprintf(msg, "%.4s  %lu KB", code[0] ? code : ui_ext(name), (size + 1023) >> 10);
	ui_text(msg, 8, 121, D_RX - 12, C_DIM);
	ui_details_fav(idx);
	ui_details_right(idx, rec, about);

	ui_fill(0, D_FOOTER_Y, SCR_W, SCR_H - D_FOOTER_Y, C_HEADER);
	ui_fill(0, D_FOOTER_Y, SCR_W, 1, C_LINE);
	ui_text(m_desc ? "A Play  L/R Rate  SEL Fav  START Info"
	               : "A Play  L/R Rate  SEL Fav  B Back", 4, D_FOOTER_Y + 1, SCR_W - 8, C_DIM);
}

u32 UI_details(u32 *show_offset, u32 *file_select)
{
	u32 idx = *show_offset + *file_select;
	u32 total = ui_total();
	u32 about = 0;
	GAME_REC rec;
	int rec_index;
	char title[100];

	if(nor_mode || idx < folder_total || idx >= total) return 0;
	ui_fill(0, 0, SCR_W, HEADER_H - 1, C_HEADER);
	ui_fill(0, HEADER_H - 1, SCR_W, 1, C_LINE);
	ui_fill(4, 4, 2, 7, C_ACCENT);
	const char *p = strrchr(currentpath, '/');
	strncpy(title, (!p || !p[1]) ? "SD CARD" : p + 1, sizeof(title) - 1);
	title[sizeof(title) - 1] = 0;
	ui_text(title, 10, 2, 190, C_TEXT);
	ui_clock_last = 0xFFFF;
	ui_details_draw(idx, &rec, &rec_index, about);

	while(1){
		VBlankIntrWait();
		VBlankIntrWait();
		if(ui_clock_tick-- == 0 || ui_clock_last == 0xFFFF){
			ui_clock_tick = 30;
			ui_draw_clock();
		}
		scanKeys();
		u16 down = keysDown();
		u16 rep = keysDownRepeat();
		if(rep & KEY_DOWN){
			if(idx + 1 < total){ idx++; about = 0; ui_details_draw(idx, &rec, &rec_index, about); }
		}
		else if(rep & KEY_UP){
			if(idx > folder_total){ idx--; about = 0; ui_details_draw(idx, &rec, &rec_index, about); }
		}
		else if(down & (KEY_L | KEY_R)){
			u32 r = rec.rating;
			if((down & KEY_R) && r < 5) r++;
			if((down & KEY_L) && r > 0) r--;
			if(r != rec.rating){
				rec.rating = r;
				rec_index = gd_save(&rec, rec_index);
				if(!about) ui_details_stars(r);
			}
		}
		else if(down & KEY_SELECT){
			char path[MAX_path_len + 4];
			ui_item_path(idx, path, sizeof(path));
			fav_toggle_path(path);
			ui_details_fav(idx);
		}
		else if((down & KEY_START) && m_desc){
			about = !about;
			ui_details_right(idx, &rec, about);
		}
		else if(down & KEY_A){
			ui_set_index(idx, show_offset, file_select);
			return 1;
		}
		else if(down & (KEY_B | KEY_LEFT)){
			ui_set_index(idx, show_offset, file_select);
			return 0;
		}
	}
}

//---------------------------------------------------------------------------------
//Random game: a game from the library with its cover; R picks another.
static u32 rand_state = 0x2545F491;

static u32 ui_rand(void)
{
	rand_state = rand_state * 1664525u + 1013904223u;
	return rand_state >> 8;
}

static void ui_footer_hint(const char *hint)
{
	ui_fill(0, D_FOOTER_Y, SCR_W, SCR_H - D_FOOTER_Y, C_HEADER);
	ui_fill(0, D_FOOTER_Y, SCR_W, 1, C_LINE);
	ui_text(hint, 4, D_FOOTER_Y + 1, SCR_W - 8, C_DIM);
}

static const char *ui_base_name(const char *path)
{
	const char *p = strrchr(path, '/');
	return p ? p + 1 : path;
}

static void ui_random_draw(const LIB_REC *r)
{
	char code[5], disp[100], msg[40], folder[MAX_path_len];
	const char *name = ui_base_name(r->path);
	ui_display_name(name, 0, disp, sizeof(disp));
	memcpy(code, r->code, 4);
	code[4] = 0;
	ui_fill(0, HEADER_H, SCR_W, D_FOOTER_Y - HEADER_H, C_BG);
	m_title = m_year = m_genre = m_dev = m_pub = m_desc = 0;
	if(code[0]){
		ui_cover_code(code, disp, name, D_COVER_CX, D_TOP);
		meta_load(code);
	}
	else ui_draw_card(disp, name, 0, D_COVER_CX, D_TOP);

	int y = D_TOP + ui_wrap(m_title ? m_title : disp, D_RX, D_TOP, D_RW, 3, 13, C_SEL_TEXT, C_SHADOW) * 13 + 3;
	msg[0] = 0;
	if(m_year) strncat(msg, m_year, 4);
	if(m_genre){
		if(msg[0]) strcat(msg, "  ");
		strncat(msg, m_genre, sizeof(msg) - strlen(msg) - 1);
	}
	if(msg[0]){ ui_text(msg, D_RX, y, D_RW, C_ACCENT); y += 13; }
	if(m_dev || m_pub) ui_wrap(m_dev ? m_dev : m_pub, D_RX, y, D_RW, 2, 12, C_DIM, C_DIM);

	//the folder it's in
	u32 len = name - r->path;
	if(len > 1) len--;
	if(len >= sizeof(folder)) len = sizeof(folder) - 1;
	memcpy(folder, r->path, len);
	folder[len] = 0;
	ui_text(folder, 8, 121, D_RX - 12, C_DIM);
}

u32 UI_random_game(void)
{
	LIB_REC r;
	u8 dt[3];
	u32 n = LIB_count();
	u32 last = 0xFFFFFFFF;
	if(!n) return 0xBB;
	rtc_enable();
	rtc_gettime(dt);
	rtc_disenable();
	rand_state ^= (dt[0] << 16) ^ (dt[1] << 8) ^ dt[2] ^ (REG_VCOUNT << 24) ^ (ui_clock_tick * 7919);
	UI_header("RANDOM GAME");
	ui_footer_hint("A Play     R Another     B Back");
	u32 again = 1;
	while(1){
		if(again){
			u32 pick = ui_rand() % n;
			if(n > 1 && pick == last) pick = (pick + 1) % n;
			last = pick;
			if(!LIB_read(pick, &r)) return 0xBB;
			ui_random_draw(&r);
			again = 0;
		}
		VBlankIntrWait();
		VBlankIntrWait();
		UI_clock_update();
		scanKeys();
		u16 down = keysDown();
		if(down & KEY_A){
			strncpy(UI_launch_path, r.path, sizeof(UI_launch_path) - 1);
			UI_launch_path[sizeof(UI_launch_path) - 1] = 0;
			return UI_PLAY_PATH;
		}
		if(down & (KEY_R | KEY_RIGHT | KEY_SELECT)) again = 1;
		if(down & (KEY_B | KEY_START)) return 0xBB;
	}
}

//---------------------------------------------------------------------------------
//Play stats: totals and the most played games.
#define TOP_N 5
typedef struct { char key[8]; u32 sec; } TOP_ENT;
typedef struct { const char *key; char *out; u32 size; } NAME_ARG;

static u32 name_by_key(const LIB_REC *r, void *arg)
{
	NAME_ARG *a = (NAME_ARG*)arg;
	char code[5], key[8];
	memcpy(code, r->code, 4);
	code[4] = 0;
	gd_key(r->path, code, key);
	if(memcmp(key, a->key, 8)) return 0;
	ui_display_name(ui_base_name(r->path), 0, a->out, a->size);
	return 1;
}

static void fmt_time(u32 sec, char *out)
{
	if(sec >= 3600) sprintf(out, "%luh %02lum", sec / 3600, (sec / 60) % 60);
	else sprintf(out, "%lum", sec / 60);
}

static void ui_stat_tile(int x, const char *value, const char *label)
{
	ui_fill(x, 21, 74, 32, C_PANEL);
	ui_fill(x, 21, 2, 32, C_ACCENT);
	ui_text(value, x + 7, 23, 66, C_SEL_TEXT);
	ui_text(label, x + 7, 37, 66, C_DIM);
}

void UI_stats(void)
{
	FIL f;
	UINT br;
	GAME_REC buf[16];
	TOP_ENT top[TOP_N];
	u32 ntop = 0, total = 0, games = 0, launches = 0, i, j;
	char msg[40], name[100];

	memset(top, 0, sizeof(top));
	if(f_open(&f, GAMEDATA_FILE, FA_READ) == FR_OK){
		while(f_read(&f, buf, sizeof(buf), &br) == FR_OK && br >= sizeof(GAME_REC)){
			for(i = 0; i < br / sizeof(GAME_REC); i++){
				GAME_REC *g = &buf[i];
				if(!g->launches && !g->play_sec) continue;
				games++;
				launches += g->launches;
				total += g->play_sec;
				if(g->play_sec < 60) continue;
				//insert into the top list
				for(j = ntop; j > 0 && top[j-1].sec < g->play_sec; j--)
					if(j < TOP_N) top[j] = top[j-1];
				if(j < TOP_N){
					memcpy(top[j].key, g->key, 8);
					top[j].sec = g->play_sec;
					if(ntop < TOP_N) ntop++;
				}
			}
		}
		f_close(&f);
	}

	UI_header("PLAY STATS");
	ui_fill(0, HEADER_H, SCR_W, D_FOOTER_Y - HEADER_H, C_BG);
	fmt_time(total, msg);
	ui_stat_tile(4, msg, "Play time");
	sprintf(msg, "%lu", games);
	ui_stat_tile(83, msg, "Games played");
	sprintf(msg, "%lu", launches);
	ui_stat_tile(162, msg, "Launches");

	ui_fill(4, 63, 2, 7, C_ACCENT);
	ui_text("MOST PLAYED", 10, 60, 120, C_DIM);
	if(!ntop) ui_text("Nothing played yet", 10, 78, 200, C_DIM);
	for(i = 0; i < ntop; i++){
		int y = 76 + i * 14;
		char key[9];
		memcpy(key, top[i].key, 8);
		key[8] = 0;
		name[0] = 0;
		if(key[0] != '#'){
			meta_load(key);
			if(m_title){ strncpy(name, m_title, sizeof(name) - 1); name[sizeof(name) - 1] = 0; }
		}
		if(!name[0]){
			NAME_ARG a = { top[i].key, name, sizeof(name) };
			if(!LIB_each(name_by_key, &a)) strcpy(name, key[0] == '#' ? "(game without a code)" : key);
		}
		ui_fill(0, y - 1, SCR_W, 14, (i & 1) ? C_BG : C_PANEL);
		sprintf(msg, "%lu", i + 1);
		ui_text(msg, 8, y, 10, C_ACCENT);
		fmt_time(top[i].sec, msg);
		u32 w = strlen(msg) * 6;
		ui_text(name, 22, y, SCR_W - 34 - w, C_TEXT);
		ui_text(msg, SCR_W - 6 - w, y, w + 2, C_DIM);
	}
	ui_footer_hint("B Back");
	while(1){
		VBlankIntrWait();
		VBlankIntrWait();
		UI_clock_update();
		scanKeys();
		if(keysDown() & (KEY_A | KEY_B | KEY_START)) return;
	}
}

//---------------------------------------------------------------------------------
//Launch menu (A on a game): a side panel over the right of the browser.
#define MENU_X        98
#define MENU_ROW_Y    52
#define MENU_ROW_H    15

void UI_menu_frame(const char *name)
{
	char disp[100];
	ui_fill(MENU_X - 1, HEADER_H, 1, SCR_H - HEADER_H, C_LINE);
	ui_fill(MENU_X, HEADER_H, SCR_W - MENU_X, SCR_H - HEADER_H, C_PANEL);
	ui_fill(MENU_X, HEADER_H, 2, MENU_ROW_Y - HEADER_H - 6, C_ACCENT);
	ui_display_name(name, 0, disp, sizeof(disp));
	ui_wrap(disp, MENU_X + 7, HEADER_H + 4, SCR_W - MENU_X - 10, 2, 13, C_SEL_TEXT, C_SHADOW);
	ui_fill(MENU_X, MENU_ROW_Y - 5, SCR_W - MENU_X, 1, C_LINE);
	ui_fill(MENU_X, D_FOOTER_Y, SCR_W - MENU_X, SCR_H - D_FOOTER_Y, C_HEADER);
	ui_text(gl_menu_btn, MENU_X + 5, D_FOOTER_Y + 1, SCR_W - MENU_X - 6, C_DIM);
}

void UI_menu_row(u32 line, const char *label, const char *value, u16 color, u32 selected)
{
	int y = MENU_ROW_Y + line * MENU_ROW_H;
	ui_fill(MENU_X + 2, y - 2, SCR_W - MENU_X - 4, MENU_ROW_H, selected ? C_SEL_BG : C_PANEL);
	if(selected) ui_fill(MENU_X + 2, y - 2, 2, MENU_ROW_H, C_ACCENT);
	u16 c = selected ? C_SEL_TEXT : color;
	ui_text(label, MENU_X + 8, y, SCR_W - MENU_X - 12, c);
	if(value){
		u32 w = strlen(value) * 6;
		ui_text(value, SCR_W - 6 - w, y, w + 2, selected ? C_ACCENT : c);
	}
}

//---------------------------------------------------------------------------------
//Shared with the settings and help screens (ui_settings.c)
void UI_fill(int x, int y, int w, int h, u16 c) { ui_fill(x, y, w, h, c); }
u32 UI_text(const char *str, int x, int y, u32 maxpx, u16 c) { return ui_text(str, x, y, maxpx, c); }
u32 UI_wrap(const char *str, int x, int y, u32 maxpx, u32 maxlines, u32 lineh, u16 c)
{
	return ui_wrap(str, x, y, maxpx, maxlines, lineh, c, c);
}

void UI_header(const char *title)
{
	ui_fill(0, 0, SCR_W, HEADER_H - 1, C_HEADER);
	ui_fill(0, HEADER_H - 1, SCR_W, 1, C_LINE);
	ui_fill(4, 4, 2, 7, C_ACCENT);
	ui_text(title, 10, 2, 190, C_TEXT);
	ui_clock_last = 0xFFFF;
	ui_clock_tick = 0;
}

void UI_clock_update(void)
{
	if(ui_clock_tick-- == 0 || ui_clock_last == 0xFFFF){
		ui_clock_tick = 30;
		ui_draw_clock();
	}
}
