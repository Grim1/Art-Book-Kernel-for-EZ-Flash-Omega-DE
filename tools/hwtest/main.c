//GBA hardware test ROM: runs every test once at power-on, then shows the list.
#include <gba.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

#include "hwtest.h"
#include "../../source/asc126.h"

//Patched by build.py for each file it makes (the marker must stay unique in the ROM).
const volatile VARIANT variant __attribute__((aligned(4))) = { "HWTEST_VARIANT!", 0, 0, 0, 0 };
//Lets emulators turn on their RTC; real carts ignore it.
const char rtc_id[12] __attribute__((aligned(4), used)) = "SIIRTC_V001";

//---------------------------------------------------------------------------------
#define SCR_W     240
#define SCR_H     160
#define RGB(r,g,b) ((r) | ((g) << 5) | ((b) << 10))
#define C_BG      RGB(3,3,5)
#define C_HEADER  RGB(1,1,2)
#define C_LINE    RGB(9,9,13)
#define C_ACCENT  RGB(31,19,6)
#define C_TEXT    RGB(27,27,28)
#define C_DIM     RGB(14,14,17)
#define C_SEL_BG  RGB(9,10,16)

static const u16 res_color[] = { RGB(8,26,10), RGB(31,8,6), RGB(31,24,4), RGB(10,18,30), RGB(14,14,17) };
static const char *const res_name[] = { "PASS", "FAIL", "WARN", "INFO", "SKIP" };

static void fill(int x, int y, int w, int h, u16 c)
{
	int i, j;
	if(x < 0){ w += x; x = 0; }
	if(y < 0){ h += y; y = 0; }
	if(x + w > SCR_W) w = SCR_W - x;
	if(y + h > SCR_H) h = SCR_H - y;
	for(j = 0; j < h; j++){
		u16 *p = (u16*)VRAM + (y + j) * SCR_W + x;
		for(i = 0; i < w; i++) p[i] = c;
	}
}

//12x8 font from the kernel, 6 pixels per character. Returns the x after the text.
static int text(int x, int y, const char *s, u16 c, int maxx)
{
	for(; *s && x + 6 <= maxx; s++, x += 6){
		const u8 *g = &ASC_DATA[((u8)*s & 0x7F) * 12];
		int row, bit;
		for(row = 0; row < 12; row++){
			if(y + row < 0 || y + row >= SCR_H) continue;
			u16 *p = (u16*)VRAM + (y + row) * SCR_W + x;
			for(bit = 0; bit < 8 && x + bit < SCR_W; bit++)
				if(g[row] & (0x80 >> bit)) p[bit] = c;
		}
	}
	return x;
}

//---------------------------------------------------------------------------------
#define MAX_RESULTS 96
typedef struct { u8 res; char name[23]; char detail[72]; } RESULT;
static RESULT results[MAX_RESULTS] EWRAM_BSS;
static u32 n_results;
static u32 counts[5];

#define HEADER_H  16
#define ROW_Y0    18
#define ROW_H     12
#define ROWS      9
#define DETAIL_Y  (ROW_Y0 + ROWS * ROW_H + 2)
#define FOOTER_Y  148

static const char *variant_name(void)
{
	static const char *const n[] = { "no save", "SRAM 32K", "EEPROM 512B", "EEPROM 8K", "Flash 64K", "Flash 128K" };
	return variant.save < 6 ? n[variant.save] : "?";
}

static void draw_header(const char *right)
{
	fill(0, 0, SCR_W, HEADER_H - 1, C_HEADER);
	fill(0, HEADER_H - 1, SCR_W, 1, C_LINE);
	fill(4, 4, 2, 7, C_ACCENT);
	int x = text(10, 2, "HW TEST", C_TEXT, SCR_W);
	text(x + 6, 2, variant_name(), C_DIM, SCR_W);
	if(right) text(SCR_W - 4 - strlen(right) * 6, 2, right, C_DIM, SCR_W);
}

static void draw_row(u32 i, u32 top, u32 sel)
{
	if(i < top || i >= top + ROWS) return;
	int y = ROW_Y0 + (i - top) * ROW_H;
	fill(0, y, SCR_W - 3, ROW_H, i == sel ? C_SEL_BG : C_BG);
	if(i == sel) fill(0, y, 2, ROW_H, C_ACCENT);
	if(i >= n_results) return;
	RESULT *r = &results[i];
	fill(5, y + 1, 28, 10, res_color[r->res]);
	text(7, y, res_name[r->res], C_HEADER, 34);
	int x = text(38, y, r->name, C_TEXT, SCR_W - 4);
	text(x + 6, y, r->detail, C_DIM, SCR_W - 4);
}

static void draw_detail(u32 sel)
{
	fill(0, DETAIL_Y - 2, SCR_W, FOOTER_Y - DETAIL_Y + 2, C_BG);
	fill(0, DETAIL_Y - 2, SCR_W, 1, C_LINE);
	if(sel >= n_results) return;
	RESULT *r = &results[sel];
	//detail wrapped over two lines of 38 characters
	char line[40];
	u32 len = strlen(r->detail), n = len > 38 ? 38 : len;
	memcpy(line, r->detail, n); line[n] = 0;
	text(6, DETAIL_Y, line, C_TEXT, SCR_W);
	if(len > 38){
		u32 m = len - 38 > 38 ? 38 : len - 38;
		memcpy(line, r->detail + 38, m); line[m] = 0;
		text(6, DETAIL_Y + 12, line, C_TEXT, SCR_W);
	}
}

static void draw_footer(const char *msg, u16 c)
{
	fill(0, FOOTER_Y, SCR_W, SCR_H - FOOTER_Y, C_HEADER);
	fill(0, FOOTER_Y, SCR_W, 1, C_LINE);
	text(4, FOOTER_Y + 1, msg, c, SCR_W);
}

static u32 list_top;

void result(u32 res, const char *name, const char *fmt, ...)
{
	va_list ap;
	if(n_results >= MAX_RESULTS) return;
	RESULT *r = &results[n_results];
	r->res = res;
	strncpy(r->name, name, sizeof(r->name) - 1);
	r->name[sizeof(r->name) - 1] = 0;
	va_start(ap, fmt);
	vsnprintf(r->detail, sizeof(r->detail), fmt, ap);
	va_end(ap);
	counts[res]++;
	n_results++;
	//follow the newest result while the tests run
	if(n_results > ROWS) list_top = n_results - ROWS;
	u32 i;
	for(i = list_top; i < list_top + ROWS; i++) draw_row(i, list_top, 0xFFFF);
}

void status(const char *fmt, ...)
{
	char msg[48];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(msg, sizeof(msg), fmt, ap);
	va_end(ap);
	draw_footer(msg, C_ACCENT);
}

//---------------------------------------------------------------------------------
volatile u32 frames;
static void vblank_irq(void) { frames++; }

void wait_frames(u32 n)
{
	u32 end = frames + n;
	while((s32)(frames - end) < 0) VBlankIntrWait();
}

void cycles_start(void)
{
	REG_TM2CNT_H = 0;
	REG_TM3CNT_H = 0;
	REG_TM2CNT_L = 0;
	REG_TM3CNT_L = 0;
	REG_TM3CNT_H = TIMER_START | TIMER_COUNT;
	REG_TM2CNT_H = TIMER_START;
}

u32 cycles_now(void)
{
	u16 hi, lo, hi2;
	do{
		hi = REG_TM3CNT_L;
		lo = REG_TM2CNT_L;
		hi2 = REG_TM3CNT_L;
	}while(hi != hi2);
	return ((u32)hi << 16) | lo;
}

//Breakpoint for the emulator check (tools/hwtest/run_mgba.ps1).
void __attribute__((noinline)) tests_done(u32 fails) { __asm__ volatile("" :: "r"(fails)); }

//---------------------------------------------------------------------------------
int main(void)
{
	irqInit();
	irqSet(IRQ_VBLANK, vblank_irq);
	irqEnable(IRQ_VBLANK);
	REG_WAITCNT = 0x4317;          //what most games use; tests change it and put it back
	SetMode(MODE_3 | BG2_ON);
	fill(0, 0, SCR_W, SCR_H, C_BG);
	draw_header(0);
	fill(0, DETAIL_Y - 2, SCR_W, 1, C_LINE);

	test_system();
	test_rom();
	test_save();
	test_rtc();

	char sum[40];
	sprintf(sum, "%lu pass  %lu fail  %lu warn", counts[R_PASS], counts[R_FAIL], counts[R_WARN]);
	draw_footer(sum, counts[R_FAIL] ? res_color[R_FAIL] : res_color[R_PASS]);
	tests_done(counts[R_FAIL]);

	//browse the results: Up/Down, L/R page, START runs everything again
	u32 sel = 0, top = 0, i;
	list_top = 0;
	for(i = 0; i < ROWS; i++) draw_row(i, top, sel);
	draw_detail(sel);
	wait_frames(30);
	draw_footer("Up/Down Browse   L/R Page   START Again", C_DIM);
	while(1){
		VBlankIntrWait();
		scanKeys();
		u16 k = keysDownRepeat();
		u32 old = sel;
		if((k & KEY_DOWN) && sel + 1 < n_results) sel++;
		if((k & KEY_UP) && sel) sel--;
		if(k & KEY_R) sel = (sel + ROWS < n_results) ? sel + ROWS : (n_results ? n_results - 1 : 0);
		if(k & KEY_L) sel = sel > ROWS ? sel - ROWS : 0;
		if(keysDown() & KEY_START){
			RegisterRamReset(RESET_EWRAM | RESET_VRAM | RESET_PALETTE | RESET_OAM);
			SoftReset(ROM_RESTART);
		}
		if(sel != old){
			u32 ntop = top;
			if(sel < ntop) ntop = sel;
			if(sel >= ntop + ROWS) ntop = sel - ROWS + 1;
			if(ntop != top){
				top = ntop;
				for(i = top; i < top + ROWS; i++) draw_row(i, top, sel);
			}
			else{ draw_row(old, top, sel); draw_row(sel, top, sel); }
			draw_detail(sel);
		}
	}
}
