//"Art Book" SD card browser: game list on the left, cover and info on the right.
#include <gba_base.h>
#include <gba_dma.h>
#include <gba_video.h>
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

//Palette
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

//Cover buffer: second half of pReadCache (Clear() only uses the first 480 bytes)
#define COVER_BUF     (pReadCache + 0x10000)

//---------------------------------------------------------------------------------
static u32 ui_valid;
static u32 ui_offset;
static u32 ui_select;
static u32 ui_rest;
static u32 ui_cover_pending;
static u32 ui_clock_tick;
static u32 ui_clock_last = 0xFFFF;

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
static void ui_wrap(const char *str, int x, int y, u32 maxpx, u32 maxlines, u32 lineh, u16 c, u16 shadow)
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
}

//---------------------------------------------------------------------------------
//Items
static u32 ui_total(void)
{
	return folder_total + game_total_SD;
}

static const char *ui_item_name(u32 idx, u32 *is_folder)
{
	if(idx < folder_total){
		*is_folder = 1;
		return pFolder[idx].filename;
	}
	*is_folder = 0;
	return pFilename_buffer[idx - folder_total].filename;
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
	while(*s){ h ^= (u8)*s++; h *= 16777619u; }
	return h;
}

//---------------------------------------------------------------------------------
//Icons (6x9, drawn left of the name)
static void ui_icon(u32 is_folder, const char *name, int x, int y, u32 selected)
{
	if(is_folder){
		ui_fill(x, y + 2, 3, 1, C_ACCENT);
		ui_fill(x, y + 3, 8, 6, C_ACCENT);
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

	ui_fill(0, y, LIST_W, ROW_H, selected ? C_SEL_BG : C_BG);
	if(idx >= ui_total()) return;

	u32 is_folder;
	const char *name = ui_item_name(idx, &is_folder);
	char disp[100];
	ui_display_name(name, is_folder, disp, sizeof(disp));

	if(selected) ui_fill(0, y, 2, ROW_H, C_ACCENT);
	ui_icon(is_folder, name, 4, y + 1, selected);
	ui_text(disp, TEXT_X, y + 1, LIST_W - TEXT_X - 2, selected ? C_SEL_TEXT : (is_folder ? C_TEXT : RGB(22,22,24)));
}

static void ui_draw_footer(u32 show_offset, u32 file_select)
{
	char msg[24];
	ui_fill(0, FOOTER_Y, LIST_W, SCR_H - FOOTER_Y, C_BG);
	u32 total = ui_total();
	sprintf(msg, "%lu / %lu", total ? show_offset + file_select + 1 : 0, total);
	ui_text(msg, 6, FOOTER_Y, LIST_W - 8, C_DIM);
	//scroll position bar
	if(total > ROWS){
		int span = ROWS * ROW_H;
		int bar = span * ROWS / total;
		if(bar < 6) bar = 6;
		int pos = (span - bar) * show_offset / (total - ROWS);
		ui_fill(LIST_W - 2, ROW_Y0, 1, span, C_LINE);
		ui_fill(LIST_W - 2, ROW_Y0 + pos, 1, bar, C_DIM);
	}
}

static void ui_draw_header(void)
{
	char title[100];
	ui_fill(0, 0, SCR_W, HEADER_H - 1, C_HEADER);
	ui_fill(0, HEADER_H - 1, SCR_W, 1, C_LINE);
	const char *p = strrchr(currentpath, '/');
	if(!p || !p[1]) strcpy(title, "SD CARD");
	else{
		strncpy(title, p + 1, sizeof(title) - 1);
		title[sizeof(title) - 1] = 0;
	}
	ui_fill(4, 4, 2, 7, C_ACCENT);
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
static void ui_draw_card(const char *disp, const char *name, u32 is_folder)
{
	int x = COVER_CX - CARD_W / 2;
	int y = COVER_Y;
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
	char msg[40];
	u32 is_folder;

	ui_fill(PANEL_X, INFO_Y - 2, PANEL_W, SCR_H - INFO_Y + 2, C_PANEL);
	if(idx >= ui_total()) return;

	const char *name = ui_item_name(idx, &is_folder);
	ui_display_name(name, is_folder, disp, sizeof(disp));
	ui_wrap(disp, INFO_X, INFO_Y, INFO_W, 2, 13, C_TEXT, C_SHADOW);

	if(is_folder)
		strcpy(msg, "Folder");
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
static u32 ui_game_code(const char *name, char code[5])
{
	FIL f;
	UINT br;
	u32 i;
	if(f_open(&f, name, FA_READ) != FR_OK) return 0;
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

static void ui_show_cover(u32 idx)
{
	u32 is_folder;
	char disp[100];
	char code[5];
	u32 w, h;

	ui_clear_cover();
	if(idx >= ui_total()) return;
	const char *name = ui_item_name(idx, &is_folder);
	ui_display_name(name, is_folder, disp, sizeof(disp));

	if(!is_folder && ui_is_gba(name) && ui_game_code(name, code)){
		if(ui_load_cover(code, &w, &h)){
			int x = COVER_CX - w / 2;
			int y = COVER_Y + (UI_COVER_MAX_H - h) / 2;
			ui_frame(x, y, w, h);
			DrawPic((u16*)(COVER_BUF + 16), x, y, w, h, 0, 0, 1);
			return;
		}
		if(ui_load_screenshot(code)){
			//crop the 120x80 shot to 104 wide
			u16 *src = (u16*)(COVER_BUF + 0x36) + 8;
			int x = COVER_CX - 52;
			int y = COVER_Y + 8;
			u32 row;
			ui_frame(x, y, 104, 80);
			for(row = 0; row < 80; row++)
				dmaCopy(src + row * 120, VideoBuffer + (y + row) * SCR_W + x, 104 * 2);
			return;
		}
	}
	ui_draw_card(disp, name, is_folder);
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
void UI_browser_reset(void)
{
	ui_valid = 0;
}

void UI_browser_update(u32 show_offset, u32 file_select)
{
	u32 line;
	u32 moved = 0;

	if(!ui_valid){
		ui_fill(0, HEADER_H, LIST_W, SCR_H - HEADER_H, C_BG);
		ui_fill(LIST_W, HEADER_H, 1, SCR_H - HEADER_H, C_LINE);
		ui_fill(PANEL_X, HEADER_H, PANEL_W, SCR_H - HEADER_H, C_PANEL);
		ui_draw_header();
		if(ui_total() == 0)
			ui_text("No files here", 8, ROW_Y0 + 2, LIST_W - 10, C_DIM);
		for(line = 0; line < ROWS; line++)
			ui_draw_row(line, show_offset, file_select);
		moved = 1;
	}
	else if(show_offset != ui_offset){
		for(line = 0; line < ROWS; line++)
			ui_draw_row(line, show_offset, file_select);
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
	ui_valid = 1;
	ui_offset = show_offset;
	ui_select = file_select;
}

void UI_browser_idle(u32 show_offset, u32 file_select)
{
	if(ui_cover_pending && ++ui_rest >= COVER_DELAY){
		ui_cover_pending = 0;
		ui_show_cover(show_offset + file_select);
	}
	if(ui_clock_tick-- == 0 || ui_clock_last == 0xFFFF){
		ui_clock_tick = 30;
		ui_draw_clock();
	}
}
