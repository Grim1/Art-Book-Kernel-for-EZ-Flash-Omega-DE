//UI preview ROM: runs the real ui_browser.c and draw.c with a fake SD card and
//scripted button presses, so the browser can be checked in mGBA without Omega
//hardware. build_preview.ps1 dumps VRAM at each scene_ready() via mGBA's GDB stub.
#include <gba_base.h>
#include <gba_video.h>
#include <gba_interrupt.h>
#include <gba_systemcalls.h>
#include <gba_input.h>
#include <string.h>

#include "ez_define.h"
#include "ff.h"
#include "ezkernel.h"
#include "ui_browser.h"
#include "showcht.h"
void Show_KEY_val(u32 total, u32 Select, u32 showoffset);
void Show_num(u32 totalcount, u32 select);
#include "test_cover.h"
#include "lang.h"
#include "helpwindow.h"
#include "draw.h"

#define SCENES 20     //must match build_preview.ps1

u8 pReadCache[MAX_pReadCache_size] EWRAM_BSS;
FM_FILE_FS pFilename_buffer[MAX_files] EWRAM_BSS;
FM_Folder_FS pFolder[MAX_folder] EWRAM_BSS;
TCHAR currentpath[MAX_path_len] = "/GBA";
u32 game_total_SD;
FM_NOR_FS pNorFS[MAX_NOR] EWRAM_BSS;
u32 game_total_NOR;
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
static char fav_file[2048] = "/GBA/Golden Sun.gba\n/GBA/RPG/Mother 3 (Japan) [T-En by Tomato].gba\n/GBA/Tetris Worlds.gba\n";
static u32 writing;
static const char meta_agse[] = "title=Golden Sun\nyear=2001\ngenre=RPG\ndev=Camelot Software Planning\npub=Nintendo\n"
	"desc=Isaac and his friends set out to stop the power of alchemy from being unleashed on the world.\n";
//one GAMEDATA record: AGSE, 4 stars, 3 launches, last played 2026-11-28
static const u8 gamedata[24] = { 'A','G','S','E',0,0,0,0, 4,0, 3,0, 0,0,0,0, 0x00,0x00,0x7C,0x5D, 0,0,0,0 };

FRESULT f_open(FIL *fp, const TCHAR *path, BYTE mode)
{
	u32 i;
	writing = 0;
	f_pos = 0;
	if(!strcmp(path, FAVORITES_FILE)){
		if(mode & FA_CREATE_ALWAYS){ fav_file[0] = 0; writing = 1; }
		f_data = (const u8*)fav_file; f_len = strlen(fav_file);
		return FR_OK;
	}
	if(!strcmp(path, COVERS_FOLDER "/" COVER_CODE ".cov")){
		f_data = test_cover; f_len = sizeof(test_cover);
		fp->obj.objsize = f_len;
		return FR_OK;
	}
	if(!strcmp(path, "/SYSTEM/META/AGSE.txt")){
		f_data = (const u8*)meta_agse; f_len = strlen(meta_agse);
		return FR_OK;
	}
	if(!strcmp(path, GAMEDATA_FILE)){
		f_data = gamedata; f_len = sizeof(gamedata);
		fp->obj.objsize = f_len;
		return FR_OK;
	}
	const char *base = strrchr(path, '/');
	base = base ? base + 1 : path;
	for(i = 0; i < sizeof(files) / sizeof(files[0]); i++){
		if(!strcmp(base, files[i].name)){
			memset(rom_header, 0, sizeof(rom_header));
			memcpy(rom_header + 0xAC, files[i].code, strlen(files[i].code));
			f_data = rom_header; f_len = sizeof(rom_header);
			return FR_OK;
		}
	}
	return FR_NO_FILE;
}
FRESULT f_write(FIL *fp, const void *buff, UINT btw, UINT *bw) { (void)fp; (void)buff; *bw = btw; return FR_OK; }
FRESULT f_stat(const TCHAR *path, FILINFO *fno)
{
	if(strcmp(path, SAVER_FOLDER "/Golden Sun.sav")) return FR_NO_FILE;
	fno->fdate = ((2026 - 1980) << 9) | (11 << 5) | 30;
	return FR_OK;
}
DWORD get_fattime(void) { return 0; }
FRESULT f_unlink(const TCHAR *path) { (void)path; return FR_OK; }
FRESULT f_opendir(DIR *dp, const TCHAR *path) { (void)dp; (void)path; return FR_NO_PATH; }
FRESULT f_readdir(DIR *dp, FILINFO *fno) { (void)dp; fno->fname[0] = 0; return FR_OK; }
FRESULT f_closedir(DIR *dp) { (void)dp; return FR_OK; }
FRESULT f_chdir(const TCHAR *path) { (void)path; return FR_NO_PATH; }
FIL gfile;
FRESULT f_lseek(FIL *fp, FSIZE_t ofs) { (void)fp; f_pos = ofs; return FR_OK; }
FRESULT f_close(FIL *fp) { (void)fp; writing = 0; return FR_OK; }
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
TCHAR *f_gets(TCHAR *buff, int len, FIL *fp)
{
	int n = 0;
	(void)fp;
	while(n < len - 1 && f_pos < f_len){
		char c = f_data[f_pos++];
		buff[n++] = c;
		if(c == '\n') break;
	}
	buff[n] = 0;
	return n ? buff : 0;
}
int f_puts(const TCHAR *str, FIL *fp)
{
	(void)fp;
	if(writing) strncat(fav_file, str, sizeof(fav_file) - strlen(fav_file) - 1);
	return strlen(str);
}

//--- fake RTC: 21:47 ---------------------------------------------------------
void rtc_enable(void) {}
void rtc_disenable(void) {}
int rtc_gettime(u8 *data) { data[0] = 0x21; data[1] = 0x47; data[2] = 0; return 0; }
void wait_btn(void) {}
int rtc_get(u8 *data) { static const u8 t[7] = { 0x26, 0x12, 0x02, 0x03, 0x21, 0x47, 0x00 }; memcpy(data, t, 7); return 0; }
void rtc_set(u8 *data) { (void)data; }

//--- settings pages: stored settings and the globals ezkernelnew.c keeps -----
u16 gl_select_lang = 0xE1E1, gl_engine_sel = 1, gl_show_Thumbnail, gl_ingame_RTC_open_status, gl_auto_save_sel,
	gl_ModeB_init, gl_led_open_sel = 1, gl_Breathing_R, gl_Breathing_G = 1, gl_Breathing_B, gl_SD_R, gl_SD_G, gl_SD_B = 1;
u16 Read_SET_info(u32 offset) { return (offset >= 5 && offset <= 10) ? 0xFFFF : (offset == 1 || offset == 13); }
void Save_SET_info(u16 *SET_info_buffer, u32 buffersize) { (void)SET_info_buffer; (void)buffersize; }
u16 Read_FPGA_ver(void) { return 0xA006; }
void Set_LED_control(u16 status) { (void)status; }
void delay(u32 R0) { (void)R0; }
void CheckSwitch(void) {}
void CheckLanguage(void) {}

//--- scripted buttons --------------------------------------------------------
//Each step: wait `frames` scanKeys() calls with no button, take scene `snap`
//(0 = none), then press `keys` for one call.
typedef struct { u8 frames; u8 snap; u16 keys; } step;
static const step *script;
static u32 script_pos, script_wait, script_snapped;
static u16 cur_keys;

void __attribute__((noinline)) scene_ready(u32 n) { __asm__ volatile("" :: "r"(n)); }

static void run_script(const step *s) { script = s; script_pos = 0; script_wait = 0; script_snapped = 0; }

void scanKeys(void)
{
	cur_keys = 0;
	if(!script) return;
	const step *s = &script[script_pos];
	if(script_wait < s->frames){ script_wait++; return; }
	if(s->snap && !script_snapped){ scene_ready(s->snap); script_snapped = 1; }
	cur_keys = s->keys;
	script_pos++;
	script_wait = 0;
	script_snapped = 0;
}
u16 keysDown(void) { return cur_keys; }
u16 keysDownRepeat(void) { return cur_keys; }
u16 keysUp(void) { return 0; }
u16 keysHeld(void) { return cur_keys; }
void setRepeat(int SetDelay, int SetRepeat) { (void)SetDelay; (void)SetRepeat; }

//-----------------------------------------------------------------------------
static void run(u32 offset, u32 select, u32 frames)
{
	UI_browser_update(offset, select);
	while(frames--){
		VBlankIntrWait();
		if(frames & 1) UI_browser_idle(offset, select);
	}
}

static const step menu_script[] = { { 4, 6, KEY_DOWN }, { 2, 0, KEY_B } };
static const step fav_script[]  = { { 12, 7, KEY_DOWN }, { 2, 0, KEY_B } };
static const step recent_script[] = { { 12, 8, KEY_B } };
static const step set_script[] = {
	{ 12, 13, KEY_A }, { 4, 0, KEY_RIGHT }, { 4, 14, KEY_B },
	{ 1, 0, KEY_DOWN }, { 1, 0, KEY_DOWN }, { 1, 0, KEY_DOWN }, { 1, 0, KEY_DOWN }, { 1, 0, KEY_DOWN },
	{ 1, 0, KEY_DOWN }, { 1, 0, KEY_DOWN }, { 1, 0, KEY_DOWN }, { 1, 0, KEY_DOWN }, { 1, 0, KEY_DOWN },
	{ 1, 0, KEY_DOWN }, { 1, 0, KEY_DOWN }, { 1, 0, KEY_DOWN }, { 4, 15, KEY_A }, { 4, 16, KEY_B }, { 2, 0, KEY_L } };
static const step help_script[] = { { 12, 17, KEY_B } };
static const step details_script[] = { { 12, 9, KEY_START }, { 2, 10, KEY_B } };

int main(void)
{
	u32 i, off, sel;
	irqInit();
	irqEnable(IRQ_VBLANK);
	SetMode(MODE_3 | BG2_ENABLE);
	LoadEnglish();

	folder_total = 2;
	for(i = 0; i < folder_total; i++) strcpy(pFolder[i].filename, folders[i]);
	game_total_SD = sizeof(files) / sizeof(files[0]);
	for(i = 0; i < game_total_SD; i++){
		strcpy(pFilename_buffer[i].filename, files[i].name);
		pFilename_buffer[i].filesize = files[i].size;
	}

	UI_browser_reset();
	run(0, 0, 30); scene_ready(1);   //folder
	run(0, 4, 30); scene_ready(2);   //game with a cover (and a favorite)
	run(0, 5, 30); scene_ready(3);   //game without a cover: generated card
	run(3, 6, 30); scene_ready(4);   //scrolled, long name
	off = 3; sel = 6;                //R: jump to the next letter
	UI_jump_letter(&off, &sel, 1);
	run(off, sel, 8); scene_ready(5);

	run_script(menu_script);
	UI_start_menu(off, sel);
	UI_browser_reset();

	run_script(fav_script);
	UI_show_favorites();

	static char recent[3][512] = { "/GBA/Metroid Fusion.gba", "/GBA/Wario Land 4.gba", "/GBA/Zelda DX.gb" };
	run_script(recent_script);
	UI_show_list("Recently played", (const char*)recent, 512, 3);

	off = 0; sel = 4;                //details of Golden Sun, then its description
	run_script(details_script);
	UI_details(&off, &sel);

	//launch menu over the browser (rows as Show_MENU draws them, English strings)
	UI_browser_reset();
	run(0, 4, 20);
	static const char *rows[] = { "CLEAN BOOT", "BOOT WITH ADDON", "WRITE TO NOR CLEAN", "WRITE TO NOR ADDON", "SAVE TYPE", "CHEAT(0)" };
	UI_menu_frame("Golden Sun.gba");
	for(i = 0; i < 6; i++)
		UI_menu_row(i, rows[i], i == 4 ? "<  AUTO  >" : 0, i == 0 ? RGB(31,19,6) : (i == 5 ? RGB(12,12,16) : RGB(31,31,31)), i == 0);
	scene_ready(11);

	//NOR list
	static const char *nor[] = { "Golden Sun.gba", "Metroid Fusion.gba", "Wario Land 4.gba" };
	game_total_NOR = 3;
	for(i = 0; i < 3; i++){
		strcpy(pNorFS[i].filename, nor[i]);
		pNorFS[i].filesize = 8 << 20;
	}
	memcpy(pNorFS[0].gamename + 12, "AGSE", 4);
	UI_browser_mode(1);
	run(0, 0, 30); scene_ready(12);

	//settings and help pages: the themed image.bin is appended at 0x08100000
	run_script(set_script); Setting_window();
	run_script(help_script); Show_help_window();

	//pop-ups over the browser
	UI_browser_mode(0);
	UI_browser_reset();
	run(0, 5, 20);
	UI_dialog(gl_delete_file, 3);
	UI_dialog_wrap(0, "Castlevania - Aria of Sorrow (USA).gba", 3, C_TEXT);
	UI_dialog_hint("A Delete     B Cancel");
	scene_ready(18);

	UI_browser_reset();
	run(0, 4, 20);
	UI_menu_frame("Golden Sun.gba");
	for(i = 0; i < 6; i++)
		UI_menu_row(i, rows[i], i == 4 ? "<  AUTO  >" : 0, RGB(31,31,31), i == 2);
	UI_progress(gl_writing, 5 << 20, 16 << 20);
	scene_ready(19);

	//cheat list
	{
		static const struct { u8 sec; u8 on; const char *name; } cht[] = {
			{ 1, 0, "Infinite HP" }, { 0, 1, "Party member 1" }, { 0, 0, "Party member 2" }, { 0, 0, "All party members" },
			{ 1, 0, "Max coins" }, { 0, 0, "999999 coins" }, { 1, 0, "Walk through walls" }, { 0, 0, "Hold L" },
			{ 0, 0, "Always on" }, { 1, 0, "Encounters" }, { 0, 0, "Never" }, { 0, 0, "Always" },
		};
		extern u8 *pCHTbuffer;
		u32 n = sizeof(cht) / sizeof(cht[0]);
		for(i = 0; i < n; i++){
			FM_CHT_LINE *e = &((FM_CHT_LINE*)pCHTbuffer)[i];
			e->is_section = cht[i].sec;
			e->select = cht[i].on;
			strcpy(e->LINEname, cht[i].name);
		}
		UI_header("");
		UI_fill(0, 148, 240, 12, C_HEADER);
		UI_fill(0, 148, 240, 1, C_LINE);
		UI_text("A On/off     </> Page     B Done", 4, 149, 232, C_DIM);
		UI_text("Golden Sun (U)", 10, 2, 170, C_TEXT);
		UI_fill(0, 16, 240, 132, C_BG);
		Show_KEY_val(n, 2, 0);
		Show_num(n, 3);
		scene_ready(20);
	}
	while(1) VBlankIntrWait();
}
