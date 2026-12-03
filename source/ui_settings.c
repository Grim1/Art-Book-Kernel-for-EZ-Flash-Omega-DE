//Settings and help screens in the same style as the game browser: header with the
//clock, one list of settings with the selection bar, a button hint bar at the bottom.
//Replaces the stock setwindow.c, setwindow2.c and helpwindow.c (same entry points).
#include <gba_base.h>
#include <gba_video.h>
#include <gba_input.h>
#include <gba_systemcalls.h>
#include <string.h>
#include <stdio.h>

#include "ez_define.h"
#include "lang.h"
#include "ezkernel.h"
#include "RTC.h"
#include "draw.h"
#include "Ezcard_OP.h"
#include "helpwindow.h"
#include "qr_repo.h"
#include "ui_browser.h"

extern u16 gl_select_lang;
extern u16 gl_engine_sel;
extern u16 gl_ingame_RTC_open_status;
extern u16 gl_auto_save_sel;
extern u16 gl_ModeB_init;
extern u16 gl_led_open_sel;
extern u16 gl_Breathing_R, gl_Breathing_G, gl_Breathing_B;
extern u16 gl_SD_R, gl_SD_G, gl_SD_B;
extern void CheckSwitch(void);
extern void CheckLanguage(void);

//Settings as stored in NOR (also used by ezkernelnew.c for the save mode)
u16 SET_info_buffer[0x200] EWRAM_BSS;

//Checkbox, still used by the cheat list (showcht.c)
void Draw_select_icon(u32 X, u32 Y, u32 mode)
{
	Clear(X+2, Y+2, 8, 8, gl_color_text, 1);
	Clear(X+3, Y+3, 6, 6, RGB(3,3,5), 1);
	if(mode)
		Clear(X+4, Y+4, 4, 4, gl_color_selected, 1);
}

//---------------------------------------------------------------------------------
#define SCR_W       240
#define SCR_H       160
#define HEADER_H    16
#define ROW_Y0      18
#define ROW_H       13
#define ROWS        10
#define LABEL_X     10
#define VALUE_R     (SCR_W - 10)      //values end here
#define FOOTER_Y    148

#define C_ON        RGB(31,19,6)
#define C_KNOB      RGB(31,31,31)

enum {
	S_TIME, S_LANG, S_RESET, S_RTS, S_SLEEP, S_CHEAT, S_HOT1, S_HOT2, S_RTC, S_ENGINE,
	S_AUTOSAVE, S_REMEMBER, S_SHOWSYS, S_INTRO, S_MODEB, S_LED, S_BREATH, S_SDLED, S_COUNT
};

static const char *const en_label[S_COUNT] = {
	"Date & time", "Language", "Soft reset", "Save state", "Sleep", "Cheats",
	"Sleep hotkey", "Menu hotkey", "Game clock (RTC)", "Fast patch engine",
	"Backup save at boot", "Remember launch", "Show system folders", "Boot intro", "Mode B", "LED", "Breathing light", "SD activity light",
};

//The order on screen, with group headers (HDR + n) the cursor skips.
#define HDR 0x80
static const char *const group_name[4] = { "GENERAL", "STARTING GAMES", "IN-GAME ADD-ONS", "CART" };
static const u8 lines[] = {
	HDR + 0, S_TIME, S_LANG, S_SHOWSYS,
	HDR + 1, S_INTRO, S_REMEMBER, S_AUTOSAVE, S_RTC, S_ENGINE,
	HDR + 2, S_RESET, S_RTS, S_SLEEP, S_CHEAT, S_HOT1, S_HOT2,
	HDR + 3, S_MODEB, S_LED, S_BREATH, S_SDLED,
};
#define N_LINES (sizeof(lines) / sizeof(lines[0]))

static u32 line_of(u32 row)
{
	u32 i;
	for(i = 0; i < N_LINES; i++) if(lines[i] == row) return i;
	return 0;
}

static const char *const key_name[10] = { "A", "B", "SELECT", "START", "RIGHT", "LEFT", "UP", "DOWN", "R", "L" };
static const u8 key_default[2][3] = { { 9, 8, 2 }, { 9, 8, 3 } };   //L+R+SELECT, L+R+START

static u16 val[S_COUNT];        //toggles and choices
static u8 hot[2][3];            //sleep / menu hotkeys
static u8 rgb[2][3];            //breathing / SD light colors
static u8 dt[7];                //date and time being edited (decimal)
static u32 sel, top, edit, field, dirty, lang_en;   //sel: setting (S_*), top: first line shown

static u32 is_en(void) { return gl_select_lang != 0xE2E2; }

static const char *skip_spaces(const char *s)
{
	while(*s == ' ') s++;
	return s;
}

//Width in pixels of a string in the 12px font.
static u32 str_px(const char *s)
{
	u32 w = 0;
	while(*s){
		if((u8)*s < 0x80){ w += 6; s++; }
		else{ w += 12; s += s[1] ? 2 : 1; }
	}
	return w;
}

static const char *label_of(u32 row)
{
	if((row == S_HOT1 || row == S_HOT2) && val[S_RTS] && !val[S_RESET] && !val[S_SLEEP] && !val[S_CHEAT])
		return row == S_HOT1 ? "Save state key" : "Load state key";
	if(lang_en) return en_label[row];
	switch(row){
		case S_TIME: return skip_spaces(gl_time);
		case S_LANG: return "Language";
		case S_RESET: return gl_reset;
		case S_RTS: return gl_rts;
		case S_SLEEP: return gl_sleep;
		case S_CHEAT: return gl_cheat;
		case S_HOT1: return skip_spaces(gl_hot_key);
		case S_HOT2: return skip_spaces(gl_hot_key2);
		case S_RTC: return skip_spaces(gl_ingameRTC);
		case S_ENGINE: return gl_use_engine;
		case S_AUTOSAVE: return gl_auto_save;
		case S_REMEMBER: return "Remember launch";
		case S_SHOWSYS: return "Show system folders";
		case S_INTRO: return "Boot intro";
		case S_MODEB: return skip_spaces(gl_modeB_INITstr);
		case S_LED: return skip_spaces(gl_led);
		case S_BREATH: return skip_spaces(gl_Breathing_light);
		default: return skip_spaces(gl_SD_working);
	}
}

static u32 is_toggle(u32 row)
{
	return row == S_RESET || row == S_RTS || row == S_SLEEP || row == S_CHEAT || row == S_RTC ||
	       row == S_ENGINE || row == S_AUTOSAVE || row == S_REMEMBER || row == S_SHOWSYS || row == S_INTRO || row == S_LED;
}

static u32 days_in(u32 month, u32 year)
{
	static const u8 d[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
	if(month < 1 || month > 12) return 31;
	return d[month - 1] + (month == 2 && (year % 4) == 0);
}

//0 = Sunday, the RTC's numbering. year is 0..99 (2000..2099).
static u32 weekday(u32 y, u32 m, u32 d)
{
	static const u8 t[12] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
	y += 2000;
	if(m < 3) y--;
	return (y + y/4 - y/100 + y/400 + t[(m - 1) % 12] + d) % 7;
}

static const char *wkday_name(u32 w)
{
	switch(w){
		case 1: return gl_Mon;
		case 2: return gl_Tues;
		case 3: return gl_Wed;
		case 4: return gl_Thur;
		case 5: return gl_Fri;
		case 6: return gl_Sat;
		default: return gl_Sun;
	}
}

static void read_rtc(u8 *out)
{
	u8 raw[7];
	rtc_enable();
	rtc_get(raw);
	rtc_disenable();
	out[_YEAR] = UNBCD(raw[_YEAR]);
	out[_MONTH] = UNBCD(raw[_MONTH] & 0x1F);
	out[_DAY] = UNBCD(raw[_DAY] & 0x3F);
	out[_WKD] = UNBCD(raw[_WKD] & 0x7);
	out[_HOUR] = UNBCD(raw[_HOUR] & 0x3F);
	out[_MIN] = UNBCD(raw[_MIN] & 0x7F);
	out[_SEC] = UNBCD(raw[_SEC] & 0x7F);
	if(out[_YEAR] > 99) out[_YEAR] = 0;
	if(out[_MONTH] < 1 || out[_MONTH] > 12) out[_MONTH] = 1;
	if(out[_DAY] < 1 || out[_DAY] > 31) out[_DAY] = 1;
	if(out[_HOUR] > 23) out[_HOUR] = 0;
	if(out[_MIN] > 59) out[_MIN] = 0;
	if(out[_SEC] > 59) out[_SEC] = 0;
}

static u16 read_bit(u32 addr, u16 def)
{
	u16 v = Read_SET_info(addr);
	return (v == 0 || v == 1) ? v : def;
}

static void load_settings(void)
{
	u32 i, k;
	CheckSwitch();
	val[S_LANG] = is_en() ? 0 : 1;
	val[S_RESET] = read_bit(assress_v_reset, 0);
	val[S_RTS] = read_bit(assress_v_rts, 0);
	val[S_SLEEP] = read_bit(assress_v_sleep, 0);
	val[S_CHEAT] = read_bit(assress_v_cheat, 0);
	val[S_RTC] = gl_ingame_RTC_open_status;
	val[S_ENGINE] = gl_engine_sel;
	val[S_AUTOSAVE] = gl_auto_save_sel;
	val[S_REMEMBER] = read_bit(assress_remember_launch, 0);
	val[S_SHOWSYS] = read_bit(assress_show_system, 0);
	val[S_INTRO] = read_bit(assress_boot_intro, 0);
	val[S_MODEB] = gl_ModeB_init;
	val[S_LED] = gl_led_open_sel;
	rgb[0][0] = gl_Breathing_R; rgb[0][1] = gl_Breathing_G; rgb[0][2] = gl_Breathing_B;
	rgb[1][0] = gl_SD_R; rgb[1][1] = gl_SD_G; rgb[1][2] = gl_SD_B;
	for(k = 0; k < 2; k++){
		u32 base = k ? assress_edit_rtshotkey_0 : assress_edit_sleephotkey_0;
		for(i = 0; i < 3; i++){
			u16 v = Read_SET_info(base + i);
			hot[k][i] = (v > 9) ? key_default[k][i] : v;
		}
	}
}

//One write to NOR with everything, then the kernel re-reads it like at boot.
static void save_settings(void)
{
	u32 a;
	for(a = 0; a < assress_max; a++)
		SET_info_buffer[a] = Read_SET_info(a);
	SET_info_buffer[assress_language] = val[S_LANG] ? 0xE2E2 : 0xE1E1;
	SET_info_buffer[assress_v_reset] = val[S_RESET];
	SET_info_buffer[assress_v_rts] = val[S_RTS];
	SET_info_buffer[assress_v_sleep] = val[S_SLEEP];
	SET_info_buffer[assress_v_cheat] = val[S_CHEAT];
	for(a = 0; a < 3; a++){
		SET_info_buffer[assress_edit_sleephotkey_0 + a] = hot[0][a];
		SET_info_buffer[assress_edit_rtshotkey_0 + a] = hot[1][a];
	}
	SET_info_buffer[assress_engine_sel] = val[S_ENGINE];
	SET_info_buffer[assress_ingame_RTC_open_status] = val[S_RTC];
	SET_info_buffer[assress_auto_save_sel] = val[S_AUTOSAVE];
	SET_info_buffer[assress_remember_launch] = val[S_REMEMBER];
	SET_info_buffer[assress_show_system] = val[S_SHOWSYS];
	SET_info_buffer[assress_boot_intro] = val[S_INTRO];
	SET_info_buffer[assress_ModeB_INIT] = val[S_MODEB];
	SET_info_buffer[assress_led_open_sel] = val[S_LED];
	SET_info_buffer[assress_Breathing_R] = rgb[0][0];
	SET_info_buffer[assress_Breathing_G] = rgb[0][1];
	SET_info_buffer[assress_Breathing_B] = rgb[0][2];
	SET_info_buffer[assress_SD_R] = rgb[1][0];
	SET_info_buffer[assress_SD_G] = rgb[1][1];
	SET_info_buffer[assress_SD_B] = rgb[1][2];
	Save_SET_info(SET_info_buffer, 0x200);
	CheckSwitch();       //also sets the LEDs
	gl_show_system = val[S_SHOWSYS];   //straight from the screen, not read back from NOR
	CheckLanguage();
}

//---------------------------------------------------------------------------------
//Drawing

//A row of fields ending at VALUE_R; field `hl` (-1 = none) gets the edit box.
static void draw_fields(const char *const *f, const char *const *sep, u32 n, int hl, int y, u16 c)
{
	u32 i, w = 0;
	for(i = 0; i < n; i++){
		w += str_px(f[i]);
		if(i + 1 < n) w += str_px(sep[i]);
	}
	int x = VALUE_R - w;
	for(i = 0; i < n; i++){
		u32 fw = str_px(f[i]);
		if((int)i == hl){
			UI_fill(x - 1, y - 1, fw + 2, ROW_H, C_ACCENT);
			UI_text(f[i], x, y, fw + 2, C_HEADER);
		}
		else UI_text(f[i], x, y, fw + 2, c);
		x += fw;
		if(i + 1 < n){
			UI_text(sep[i], x, y, str_px(sep[i]) + 2, C_DIM);
			x += str_px(sep[i]);
		}
	}
}

static void draw_switch(u32 on, int y)
{
	int x = VALUE_R - 18;
	UI_fill(x + 1, y + 1, 16, 9, on ? C_ON : C_LINE);
	UI_fill(x, y + 2, 18, 7, on ? C_ON : C_LINE);
	UI_fill(on ? x + 10 : x + 2, y + 2, 6, 7, on ? C_KNOB : C_DIM);
}

static void draw_rgb(u32 k, int hl, int y, u32 enabled)
{
	static const u16 lit[3] = { RGB(29,6,6), RGB(6,24,8), RGB(8,12,30) };
	static const char *const ch[3] = { "R", "G", "B" };
	u32 i;
	for(i = 0; i < 3; i++){
		int x = VALUE_R - 48 + i * 17;
		u32 on = rgb[k][i];
		if((int)i == hl) UI_fill(x - 2, y - 2, 18, ROW_H + 1, C_ACCENT);
		UI_fill(x, y, 14, 11, on ? (enabled ? lit[i] : C_DIM) : C_LINE);
		UI_text(ch[i], x + 4, y, 8, on ? C_KNOB : C_BG);
	}
}

static void draw_header_line(u32 g, int y)
{
	UI_fill(0, y, SCR_W - 3, ROW_H, C_BG);
	UI_text(group_name[g], 4, y + 1, 120, C_ACCENT);
	u32 w = str_px(group_name[g]);
	UI_fill(4 + w + 4, y + 7, SCR_W - 3 - (4 + w + 4) - 6, 1, C_LINE);
}

static void draw_row(u32 row)
{
	char a[8][8];
	const char *f[8];
	u32 i;
	u32 ln = line_of(row);
	if(ln < top || ln >= top + ROWS) return;
	int y = ROW_Y0 + (ln - top) * ROW_H;
	u32 selected = (row == sel);
	u32 editing = selected && edit;
	u32 led_off = (row == S_BREATH || row == S_SDLED) && !val[S_LED];
	UI_fill(0, y, SCR_W - 3, ROW_H, selected ? C_SEL_BG : C_BG);
	if(selected) UI_fill(0, y, 2, ROW_H, C_ACCENT);
	u16 lc = led_off ? C_DIM : (selected ? C_SEL_TEXT : C_TEXT);
	UI_text(label_of(row), LABEL_X, y + 1, 128, lc);
	u16 vc = selected ? C_ACCENT : C_DIM;
	int vy = y + 1;

	if(is_toggle(row)) draw_switch(val[row], y);
	else if(row == S_TIME){
		u8 now[7];
		const u8 *t = dt;
		if(!editing){ read_rtc(now); t = now; }
		static const char *const sep[6] = { "/", "/", " ", ":", ":", " " };
		sprintf(a[0], "%u", 2000 + t[_YEAR]);
		sprintf(a[1], "%02u", t[_MONTH]);
		sprintf(a[2], "%02u", t[_DAY]);
		sprintf(a[3], "%02u", t[_HOUR]);
		sprintf(a[4], "%02u", t[_MIN]);
		sprintf(a[5], "%02u", t[_SEC]);
		for(i = 0; i < 6; i++) f[i] = a[i];
		f[6] = wkday_name(weekday(t[_YEAR], t[_MONTH], t[_DAY]));
		draw_fields(f, sep, 7, editing ? (int)field : -1, vy, vc);
	}
	else if(row == S_HOT1 || row == S_HOT2){
		static const char *const sep[2] = { " + ", " + " };
		u32 k = row == S_HOT2;
		for(i = 0; i < 3; i++) f[i] = key_name[hot[k][i]];
		draw_fields(f, sep, 3, editing ? (int)field : -1, vy, vc);
	}
	else if(row == S_LANG || row == S_MODEB){
		const char *v;
		if(row == S_LANG) v = val[S_LANG] ? skip_spaces(gl_zh_lang) : "English";
		else if(lang_en) v = val[S_MODEB] == 0 ? "Rumble" : (val[S_MODEB] == 1 ? "RAM" : "Link");
		else v = val[S_MODEB] == 0 ? gl_modeB_RUMBLE : (val[S_MODEB] == 1 ? gl_modeB_RAM : gl_modeB_LINK);
		u32 w = str_px(v);
		if(selected){
			UI_text("<", VALUE_R - w - 12, vy, 8, C_DIM);
			UI_text(">", VALUE_R - 4, vy, 8, C_DIM);
			UI_text(v, VALUE_R - w - 5, vy, w + 2, vc);
		}
		else UI_text(v, VALUE_R - w, vy, w + 2, vc);
	}
	else draw_rgb(row == S_SDLED, editing ? (int)field : -1, y + 1, !led_off);
}

static void draw_footer(void)
{
	const char *hint;
	UI_fill(0, FOOTER_Y, SCR_W, SCR_H - FOOTER_Y, C_HEADER);
	UI_fill(0, FOOTER_Y, SCR_W, 1, C_LINE);
	if(!edit) hint = "A Change   B Back   R Help";
	else if(sel == S_BREATH || sel == S_SDLED) hint = "</> Color   A On/off   B Done";
	else if(sel == S_TIME) hint = "</> Field  Up/Dn Set  A Save  B Cancel";
	else hint = "</> Key  Up/Dn Change  A OK  B Cancel";
	UI_text(hint, 4, FOOTER_Y + 1, SCR_W - 8, C_DIM);
}

static void draw_scrollbar(void)
{
	int span = ROWS * ROW_H;
	int bar = span * ROWS / N_LINES;
	int pos = (span - bar) * top / (N_LINES - ROWS);
	UI_fill(SCR_W - 2, ROW_Y0, 1, span, C_LINE);
	UI_fill(SCR_W - 2, ROW_Y0 + pos, 1, bar, C_DIM);
}

static void draw_line(u32 ln)
{
	if(ln >= N_LINES) return;
	if(lines[ln] & HDR) draw_header_line(lines[ln] - HDR, ROW_Y0 + (ln - top) * ROW_H);
	else draw_row(lines[ln]);
}

static void draw_all(void)
{
	u32 r;
	UI_header("SETTINGS");
	UI_fill(0, HEADER_H, SCR_W, FOOTER_Y - HEADER_H, C_BG);
	for(r = top; r < top + ROWS; r++) draw_line(r);
	draw_scrollbar();
	draw_footer();
}

//---------------------------------------------------------------------------------
static void move_sel(int d)
{
	u32 old = sel;
	int ln = line_of(sel);
	do ln += d; while(ln >= 0 && ln < (int)N_LINES && (lines[ln] & HDR));
	if(ln < 0 || ln >= (int)N_LINES) return;
	sel = lines[ln];
	u32 want = ln;                                  //show the group header above too
	if(ln > 0 && (lines[ln - 1] & HDR)) want = ln - 1;
	if(want < top || (u32)ln >= top + ROWS){
		if(want < top) top = want;
		else top = ln - ROWS + 1;
		u32 r;
		for(r = top; r < top + ROWS; r++) draw_line(r);
		draw_scrollbar();
	}
	else{
		draw_row(old);
		draw_row(sel);
	}
}

static void change_value(u32 row, int d)
{
	if(is_toggle(row)) val[row] = !val[row];
	else if(row == S_MODEB) val[row] = (val[row] + 3 + d) % 3;
	else if(row == S_LANG){
		val[row] = !val[row];
		if(val[row]) LoadChinese(); else LoadEnglish();
		gl_select_lang = val[row] ? 0xE2E2 : 0xE1E1;
		lang_en = !val[row];
	}
	else return;
	dirty = 1;
	if(row == S_LANG) draw_all();      //every label changes
	else{
		draw_row(row);
		if(row == S_LED){ draw_row(S_BREATH); draw_row(S_SDLED); }
		if(row == S_RTS || row == S_RESET || row == S_SLEEP || row == S_CHEAT){ draw_row(S_HOT1); draw_row(S_HOT2); }
	}
}

//Up/Down on a date/time field
static void time_step(int d)
{
	switch(field){
		case 0: dt[_YEAR] = (dt[_YEAR] + 100 + d) % 100; break;
		case 1: dt[_MONTH] = (dt[_MONTH] - 1 + 12 + d) % 12 + 1; break;
		case 2: { u32 n = days_in(dt[_MONTH], dt[_YEAR]); dt[_DAY] = (dt[_DAY] - 1 + n + d) % n + 1; } break;
		case 3: dt[_HOUR] = (dt[_HOUR] + 24 + d) % 24; break;
		case 4: dt[_MIN] = (dt[_MIN] + 60 + d) % 60; break;
		case 5: dt[_SEC] = (dt[_SEC] + 60 + d) % 60; break;
	}
	if(dt[_DAY] > days_in(dt[_MONTH], dt[_YEAR])) dt[_DAY] = days_in(dt[_MONTH], dt[_YEAR]);
}

//Up/Down on a hotkey: the next key that the other two do not use.
static void hot_step(u8 *k, int d)
{
	u32 i, v = k[field];
	for(i = 0; i < 10; i++){
		v = (v + 10 + d) % 10;
		if(v != k[(field + 1) % 3] && v != k[(field + 2) % 3]) break;
	}
	k[field] = v;
}

//Returns 1 when the edit ends.
static u32 edit_keys(u16 down, u16 rep)
{
	static u8 backup[8];
	u32 nfields = (sel == S_TIME) ? 6 : 3;
	if(edit == 1){            //just entered: keep a copy for B
		edit = 2;
		if(sel == S_TIME) read_rtc(dt);
		else if(sel == S_HOT1 || sel == S_HOT2) memcpy(backup, hot[sel == S_HOT2], 3);
	}
	if(down & KEY_LEFT){ if(field) field--; }
	else if(down & KEY_RIGHT){ if(field + 1 < nfields) field++; }
	else if(rep & (KEY_UP | KEY_DOWN)){
		int d = (rep & KEY_UP) ? 1 : -1;
		if(sel == S_TIME) time_step(d);
		else if(sel == S_HOT1 || sel == S_HOT2){ hot_step(hot[sel == S_HOT2], d); dirty = 1; }
		else{ rgb[sel == S_SDLED][field] ^= 1; dirty = 1; }
	}
	else if(down & KEY_A){
		if(sel == S_BREATH || sel == S_SDLED){ rgb[sel == S_SDLED][field] ^= 1; dirty = 1; }
		else{
			if(sel == S_TIME){
				dt[_WKD] = weekday(dt[_YEAR], dt[_MONTH], dt[_DAY]);
				rtc_enable();
				rtc_set(dt);
				rtc_disenable();
			}
			return 1;
		}
	}
	else if(down & KEY_B){
		if(sel == S_HOT1 || sel == S_HOT2) memcpy(hot[sel == S_HOT2], backup, 3);
		return 1;
	}
	else return 0;
	draw_row(sel);
	return 0;
}

//The settings screen. Returns 0 to go back to the games, 1 to go to the help screen.
u32 Setting_window(void)
{
	u32 tick = 0;
	load_settings();
	lang_en = is_en();
	edit = 0;
	dirty = 0;
	if(sel >= S_COUNT) sel = S_TIME;
	if(line_of(sel) < top || line_of(sel) >= top + ROWS || top + ROWS > N_LINES) top = 0;
	draw_all();
	while(1){
		VBlankIntrWait();
		VBlankIntrWait();
		UI_clock_update();
		if(!edit && top == 0 && ++tick >= 15){    //live seconds on the time row
			tick = 0;
			draw_row(S_TIME);
		}
		scanKeys();
		u16 down = keysDown();
		u16 rep = keysDownRepeat();
		if(edit){
			if(edit_keys(down, rep)){
				edit = 0;
				draw_row(sel);
				draw_footer();
			}
			continue;
		}
		if(rep & KEY_UP) move_sel(-1);
		else if(rep & KEY_DOWN) move_sel(1);
		else if(down & (KEY_LEFT | KEY_RIGHT)){
			if(is_toggle(sel) || sel == S_LANG || sel == S_MODEB)
				change_value(sel, (down & KEY_RIGHT) ? 1 : -1);
		}
		else if(down & KEY_A){
			if(sel == S_TIME || sel == S_HOT1 || sel == S_HOT2 || sel == S_BREATH || sel == S_SDLED){
				edit = 1;
				field = 0;
				edit_keys(0, 0);
				draw_row(sel);
				draw_footer();
			}
			else change_value(sel, 1);
		}
		else if(down & (KEY_B | KEY_L | KEY_R)){
			if(dirty){
				UI_fill(0, FOOTER_Y, SCR_W, SCR_H - FOOTER_Y, C_HEADER);
				UI_fill(0, FOOTER_Y, SCR_W, 1, C_LINE);
				UI_text("Saving...", 4, FOOTER_Y + 1, 100, C_ACCENT);
				save_settings();
			}
			return (down & KEY_R) ? 1 : 0;
		}
	}
}

//The old second settings page is part of the list now.
u32 Setting_window2(void)
{
	return Setting_window();
}

//---------------------------------------------------------------------------------
//Help: buttons on the left, manual QR code and versions on the right.
#define HELP_PANEL_X   158

void Show_help_window(void)
{
	static const char *const keys[] = { "START", "SELECT", "RIGHT", "L / R", "L + A", "HOLD A AT POWER-ON" };
	const char *text[6];
	char msg[24];
	u32 i;
	text[0] = gl_START_help;
	text[1] = gl_SELECT_help;
	text[2] = gl_RIGHT_help;
	text[3] = gl_LSTART_help;
	text[4] = gl_L_A_help;
	text[5] = "Resume the last game";

	UI_header("HELP");
	UI_fill(0, HEADER_H, HELP_PANEL_X - 1, FOOTER_Y - HEADER_H, C_BG);
	UI_fill(HELP_PANEL_X - 1, HEADER_H, 1, FOOTER_Y - HEADER_H, C_LINE);
	UI_fill(HELP_PANEL_X, HEADER_H, SCR_W - HELP_PANEL_X, FOOTER_Y - HEADER_H, C_PANEL);

	for(i = 0; i < 6; i++){
		int y = HEADER_H + 4 + i * 21;
		UI_fill(4, y + 2, 2, 7, C_ACCENT);
		UI_text(keys[i], 10, y, HELP_PANEL_X - 14, C_ACCENT);
		UI_wrap(text[i], 10, y + 10, HELP_PANEL_X - 14, 1, 12, C_TEXT);
	}

	//QR code of the project page with a quiet zone, then the versions
	int qx = HELP_PANEL_X + (SCR_W - HELP_PANEL_X - 70) / 2;
	UI_fill(qx - 3, HEADER_H + 5, 76, 76, RGB(31,31,31));
	{
		u32 x, y, px = 66 / QR_SIZE;
		int ox = qx - 3 + (76 - QR_SIZE * px) / 2, oy = HEADER_H + 5 + (76 - QR_SIZE * px) / 2;
		for(y = 0; y < QR_SIZE; y++)
			for(x = 0; x < QR_SIZE; x++)
				if(qr_bits[y * QR_STRIDE + x / 8] & (0x80 >> (x % 8)))
					UI_fill(ox + x * px, oy + y * px, px, px, RGB(0,0,0));
	}
	const char *m = "Project page";
	UI_text(m, HELP_PANEL_X + (SCR_W - HELP_PANEL_X - str_px(m)) / 2, HEADER_H + 84, SCR_W - HELP_PANEL_X, C_TEXT);

	u16 fpga = Read_FPGA_ver();
	sprintf(msg, "FW %d  Rev.%s", fpga & 0xFF, (((fpga & 0xF000) == 0xB000) || ((fpga & 0xF000) == 0xA000)) ? "B" : "A");
	UI_text("Art Book " ARTBOOK_VERSION, HELP_PANEL_X + 6, HEADER_H + 102, SCR_W - HELP_PANEL_X - 8, C_ACCENT);
	UI_text(msg, HELP_PANEL_X + 6, HEADER_H + 115, SCR_W - HELP_PANEL_X - 8, C_DIM);

	UI_fill(0, FOOTER_Y, SCR_W, SCR_H - FOOTER_Y, C_HEADER);
	UI_fill(0, FOOTER_Y, SCR_W, 1, C_LINE);
	UI_text("B Back", 4, FOOTER_Y + 1, SCR_W - 8, C_DIM);

	while(1){
		VBlankIntrWait();
		VBlankIntrWait();
		UI_clock_update();
		scanKeys();
		if(keysDown() & (KEY_B | KEY_L)) return;
	}
}
