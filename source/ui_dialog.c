//Pop-ups, the status bar and the loading screen, in the style of the game browser.
#include <gba_base.h>
#include <gba_video.h>
#include <gba_input.h>
#include <gba_systemcalls.h>
#include <string.h>
#include <stdio.h>

#include "ez_define.h"
#include "ui_browser.h"

#define SCR_W       240
#define SCR_H       160
#define DLG_X       28
#define DLG_W       184
#define DLG_TOP     24      //title strip height (accent, title, line)
#define DLG_LINE_H  13
#define DLG_HINT_H  15
#define STATUS_Y    146

static int dlg_y, dlg_h;

void UI_dialog(const char *title, u32 lines)
{
	dlg_h = DLG_TOP + lines * DLG_LINE_H + 4 + DLG_HINT_H;
	dlg_y = (SCR_H - dlg_h) / 2;
	UI_fill(DLG_X - 1, dlg_y - 1, DLG_W + 2, dlg_h + 2, C_LINE);
	UI_fill(DLG_X, dlg_y, DLG_W, dlg_h, C_PANEL);
	UI_fill(DLG_X, dlg_y, DLG_W, 2, C_ACCENT);
	UI_text(title, DLG_X + 8, dlg_y + 5, DLG_W - 16, C_SEL_TEXT);
	UI_fill(DLG_X + 6, dlg_y + DLG_TOP - 4, DLG_W - 12, 1, C_LINE);
	UI_fill(DLG_X, dlg_y + dlg_h - DLG_HINT_H, DLG_W, DLG_HINT_H, C_HEADER);
}

void UI_dialog_line(u32 line, const char *text, u16 color)
{
	int y = dlg_y + DLG_TOP + line * DLG_LINE_H;
	UI_fill(DLG_X, y - 1, DLG_W, DLG_LINE_H, C_PANEL);
	if(text) UI_text(text, DLG_X + 8, y, DLG_W - 16, color);
}

u32 UI_dialog_wrap(u32 line, const char *text, u32 maxlines, u16 color)
{
	int y = dlg_y + DLG_TOP + line * DLG_LINE_H;
	UI_fill(DLG_X, y - 1, DLG_W, maxlines * DLG_LINE_H, C_PANEL);
	return UI_wrap(text, DLG_X + 8, y, DLG_W - 16, maxlines, DLG_LINE_H, color);
}

void UI_dialog_hint(const char *hint)
{
	int y = dlg_y + dlg_h - DLG_HINT_H;
	UI_fill(DLG_X, y, DLG_W, DLG_HINT_H, C_HEADER);
	if(hint) UI_text(hint, DLG_X + 8, y + 2, DLG_W - 16, C_DIM);
}

u32 UI_dialog_ask(void)
{
	while(1){
		VBlankIntrWait();
		scanKeys();
		u16 down = keysDown();
		if(down & KEY_A) return 1;
		if(down & KEY_B) return 0;
	}
}

//---------------------------------------------------------------------------------
void UI_status(const char *text, u16 color)
{
	UI_fill(0, STATUS_Y, SCR_W, 1, C_LINE);
	UI_fill(0, STATUS_Y + 1, SCR_W, SCR_H - STATUS_Y - 1, C_HEADER);
	if(text) UI_text(text, 6, STATUS_Y + 2, SCR_W - 12, color);
}

void UI_progress(const char *label, u32 done, u32 total)
{
	char msg[12];
	static const char *last;
	u32 kb = total >> 10;
	u32 pct = kb ? (done >> 10) * 100 / kb : 0;
	if(pct > 100) pct = 100;
	if(label != last || done == 0){        //the label only needs drawing once
		UI_status(label, C_TEXT);
		last = label;
	}
	int bx = 112, bw = 90, by = STATUS_Y + 6;
	UI_fill(bx, by, bw, 4, C_LINE);
	UI_fill(bx, by, bw * pct / 100, 4, C_ACCENT);
	sprintf(msg, "%3lu%%", pct);
	UI_fill(bx + bw + 4, STATUS_Y + 1, SCR_W - bx - bw - 4, SCR_H - STATUS_Y - 1, C_HEADER);
	UI_text(msg, bx + bw + 6, STATUS_Y + 2, 30, C_DIM);
}

void UI_loading(const char *text)
{
	u32 w = 0;
	const char *s;
	for(s = text; *s; ){
		if((u8)*s < 0x80){ w += 6; s++; }
		else{ w += 12; s += s[1] ? 2 : 1; }
	}
	UI_fill(0, 0, SCR_W, SCR_H, C_BG);
	UI_text(text, (SCR_W - w) / 2, 68, SCR_W, C_TEXT);
	UI_fill((SCR_W - 24) / 2, 84, 24, 2, C_ACCENT);
}
