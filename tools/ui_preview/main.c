//UI preview ROM: runs the real ui_browser.c and draw.c with a fake SD card,
//so the browser screen can be checked in mGBA without Omega hardware.
//It draws a few scenes; build_preview.ps1 dumps VRAM at each scene_ready() via mGBA's GDB stub.
#include <gba_base.h>
#include <gba_video.h>
#include <gba_interrupt.h>
#include <gba_systemcalls.h>
#include <string.h>

#include "ez_define.h"
#include "ff.h"
#include "ezkernel.h"
#include "ui_browser.h"
#include "test_cover.h"

u8 pReadCache[MAX_pReadCache_size] EWRAM_BSS;
FM_FILE_FS pFilename_buffer[MAX_files] EWRAM_BSS;
FM_Folder_FS pFolder[MAX_folder] EWRAM_BSS;
TCHAR currentpath[MAX_path_len] = "/GBA";
u32 game_total_SD;
u32 folder_total;

static const char *folders[] = { "Hacks", "Homebrew" };
static const struct { const char *name; const char *code; u32 size; } files[] = {
	{ "Advance Wars.gba",                              "AWRE", 8 << 20 },
	{ "Castlevania - Aria of Sorrow (USA).gba",         "A2CE", 8 << 20 },
	{ "Golden Sun.gba",                                 "AGSE", 8 << 20 },
	{ "Metroid Fusion.gba",                             "AMTE", 8 << 20 },
	{ "Mother 3 (Japan) [T-En by Tomato].gba",          "A3UJ", 32 << 20 },
	{ "My Homebrew Game.gba",                           "",     300 << 10 },
	{ "Pokemon - Emerald Version (USA, Europe).gba",    "BPEE", 16 << 20 },
	{ "Tactics Ogre - The Knight of Lodis.gba",         "ATOE", 8 << 20 },
	{ "The Legend of Zelda - The Minish Cap.gba",       "BZME", 16 << 20 },
	{ "Tetris Worlds.gba",                              "ATWE", 4 << 20 },
	{ "Wario Land 4.gba",                               "AWAE", 8 << 20 },
	{ "Zelda DX.gb",                                    "",     1 << 20 },
};
#define COVER_CODE "AGSE"

//--- fake FatFs: one open file at a time --------------------------------------
static const u8 *f_data;
static u32 f_len, f_pos;
static u8 rom_header[0xB0];

FRESULT f_open(FIL *fp, const TCHAR *path, BYTE mode)
{
	u32 i;
	(void)fp; (void)mode;
	if(!strcmp(path, COVERS_FOLDER "/" COVER_CODE ".cov")){
		f_data = test_cover; f_len = sizeof(test_cover); f_pos = 0;
		return FR_OK;
	}
	for(i = 0; i < sizeof(files) / sizeof(files[0]); i++){
		if(!strcmp(path, files[i].name)){
			memset(rom_header, 0, sizeof(rom_header));
			memcpy(rom_header + 0xAC, files[i].code, strlen(files[i].code));
			f_data = rom_header; f_len = sizeof(rom_header); f_pos = 0;
			return FR_OK;
		}
	}
	return FR_NO_FILE;
}
FRESULT f_lseek(FIL *fp, FSIZE_t ofs) { (void)fp; f_pos = ofs; return FR_OK; }
FRESULT f_close(FIL *fp) { (void)fp; return FR_OK; }
FRESULT f_read(FIL *fp, void *buff, UINT btr, UINT *br)
{
	(void)fp;
	if(f_pos > f_len) f_pos = f_len;
	if(btr > f_len - f_pos) btr = f_len - f_pos;
	memcpy(buff, f_data + f_pos, btr);
	f_pos += btr;
	*br = btr;
	return FR_OK;
}

//--- fake RTC: 21:47 ---------------------------------------------------------
void rtc_enable(void) {}
void rtc_disenable(void) {}
int rtc_gettime(u8 *data) { data[0] = 0x21; data[1] = 0x47; data[2] = 0; return 0; }
void wait_btn(void) {}

//-----------------------------------------------------------------------------
void __attribute__((noinline)) scene_ready(u32 n) { __asm__ volatile("" :: "r"(n)); }

static void run(u32 offset, u32 select, u32 frames)
{
	UI_browser_update(offset, select);
	while(frames--){
		VBlankIntrWait();
		if(frames & 1) UI_browser_idle(offset, select);
	}
}

int main(void)
{
	u32 i;
	irqInit();
	irqEnable(IRQ_VBLANK);
	SetMode(MODE_3 | BG2_ENABLE);

	folder_total = 2;
	for(i = 0; i < folder_total; i++) strcpy(pFolder[i].filename, folders[i]);
	game_total_SD = sizeof(files) / sizeof(files[0]);
	for(i = 0; i < game_total_SD; i++){
		strcpy(pFilename_buffer[i].filename, files[i].name);
		pFilename_buffer[i].filesize = files[i].size;
	}

	UI_browser_reset();
	run(0, 0, 30); scene_ready(1);   //folder
	run(0, 4, 30); scene_ready(2);   //game with a cover
	run(0, 5, 30); scene_ready(3);   //game without a cover: generated card
	run(3, 6, 30); scene_ready(4);   //scrolled, long name
	run(4, 9, 30); scene_ready(5);   //non-GBA file
	while(1) VBlankIntrWait();
}
