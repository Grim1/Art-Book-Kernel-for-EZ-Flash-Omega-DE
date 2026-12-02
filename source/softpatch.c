//Soft patching: when a game has <name>.ips or <name>.ups next to it, the patch is
//applied to the copy in PSRAM after the ROM is loaded. The file on the SD card is
//never changed. Only used for PSRAM boots (clean or with add-ons), not NOR writes.
#include <gba_base.h>
#include <gba_input.h>
#include <gba_systemcalls.h>
#include <gba_dma.h>
#include <string.h>
#include <stdio.h>

#include "ez_define.h"
#include "ff.h"
#include "ezkernel.h"
#include "Ezcard_OP.h"
#include "GBApatch.h"
#include "ui_browser.h"
#include "softpatch.h"
#include "draw.h"

extern void GBA_patch_init(void);

#define SP_MAX_ROM   0x2000000                 //32 MB
#define SP_BUF       (pReadCache)              //patch file is read through this
#define SP_BUF_SIZE  0x8000

static FIL sp_file;
static u32 sp_pos, sp_len, sp_read, sp_total;
static u16 sp_page = 0xFFFF;

//---------------------------------------------------------------------------------
//PSRAM, one byte at a time (the cart bus takes 16-bit writes)
static vu16 *ps_ptr(u32 addr)
{
	u16 page = (addr >> 23) * 0x1000;
	if(page != sp_page){
		SetPSRampage(page);
		sp_page = page;
	}
	return (vu16*)((u32)PSRAMBase_S98 + (addr & 0x7FFFFE));
}

static u32 ps_get(u32 addr)
{
	u16 v = *ps_ptr(addr);
	return (addr & 1) ? (v >> 8) : (v & 0xFF);
}

static void ps_put(u32 addr, u32 b)
{
	vu16 *p = ps_ptr(addr);
	u16 v = *p;
	v = (addr & 1) ? ((v & 0x00FF) | (b << 8)) : ((v & 0xFF00) | (b & 0xFF));
	*p = v;
}

//Zero from..to (not including to).
static void ps_zero(u32 from, u32 to)
{
	if(from & 1 && from < to) ps_put(from++, 0);
	while(from + 1 < to){
		*ps_ptr(from) = 0;
		from += 2;
	}
	if(from < to) ps_put(from, 0);
}

static void ps_done(void)
{
	SetPSRampage(0);
	sp_page = 0xFFFF;
}

//---------------------------------------------------------------------------------
//Patch file reader
static int rd(void)
{
	if(sp_pos >= sp_len){
		UINT br = 0;
		UI_progress("Patching", sp_read, sp_total);
		if(f_read(&sp_file, SP_BUF, SP_BUF_SIZE, &br) != FR_OK || br == 0) return -1;
		sp_len = br;
		sp_pos = 0;
		sp_read += br;
	}
	return SP_BUF[sp_pos++];
}

static u32 consumed(void) { return sp_read - sp_len + sp_pos; }

static int rd_be(u32 n, u32 *out)
{
	u32 v = 0;
	while(n--){
		int c = rd();
		if(c < 0) return 0;
		v = (v << 8) | c;
	}
	*out = v;
	return 1;
}

static int rd_varint(u32 *out)
{
	u32 v = 0, shift = 1;
	for(;;){
		int x = rd();
		if(x < 0 || shift == 0) return 0;
		v += (x & 0x7F) * shift;
		if(x & 0x80) break;
		shift <<= 7;
		v += shift;
	}
	*out = v;
	return 1;
}

//---------------------------------------------------------------------------------
static void sp_error(const char *msg)
{
	UI_dialog("PATCH", 2);
	UI_dialog_line(0, "The patch could not be applied:", C_TEXT);
	UI_dialog_line(1, msg, C_BAD);
	UI_dialog_hint("B OK");
	wait_btn();
}

//Region past the original ROM that has been zeroed so far.
static u32 sp_filled;

static void grow_to(u32 end)
{
	if(end > sp_filled){
		ps_zero(sp_filled, end);
		sp_filled = end;
	}
}

static u32 apply_ips(u32 romsize, u32 *newsize)
{
	u32 off, size, end = romsize, v;
	int c;
	u8 head[5];
	u32 i;
	for(i = 0; i < 5; i++){
		c = rd();
		if(c < 0) return 0;
		head[i] = c;
	}
	if(memcmp(head, "PATCH", 5)){ sp_error("not an IPS file"); return 0; }
	sp_filled = romsize;
	for(;;){
		if(!rd_be(3, &off)){ sp_error("the file is cut short"); return 0; }
		if(off == 0x454F46) break;              //"EOF"
		if(!rd_be(2, &size)){ sp_error("the file is cut short"); return 0; }
		if(size == 0){                          //run of one byte
			if(!rd_be(2, &size) || (c = rd()) < 0){ sp_error("the file is cut short"); return 0; }
			if(off + size > SP_MAX_ROM){ sp_error("the game would be over 32 MB"); return 0; }
			grow_to(off + size);
			for(i = 0; i < size; i++) ps_put(off + i, c);
		}
		else{
			if(off + size > SP_MAX_ROM){ sp_error("the game would be over 32 MB"); return 0; }
			grow_to(off + size);
			for(i = 0; i < size; i++){
				if((c = rd()) < 0){ sp_error("the file is cut short"); return 0; }
				ps_put(off + i, c);
			}
		}
		if(off + size > end) end = off + size;
	}
	if(rd_be(3, &v) && v < end) end = v;        //optional truncate size
	*newsize = end;
	return 1;
}

static u32 ask_wrong_version(void)
{
	UI_dialog("PATCH", 3);
	UI_dialog_line(0, "This patch was made for a", C_TEXT);
	UI_dialog_line(1, "different version of the game.", C_BAD);
	UI_dialog_line(2, "It will probably not work.", C_TEXT);
	UI_dialog_hint("A Patch anyway     B Cancel");
	for(;;){
		VBlankIntrWait();
		scanKeys();
		u16 k = keysDown();
		if(k & KEY_A) return 1;
		if(k & KEY_B) return 0;
	}
}

static u32 apply_ups(u32 romsize, u32 *newsize)
{
	u32 insize, outsize, skip, pos = 0;
	u32 end = f_size(&sp_file) - 12;            //three CRC32s at the end
	u8 head[4];
	u32 i;
	int c;
	for(i = 0; i < 4; i++){
		c = rd();
		if(c < 0) return 0;
		head[i] = c;
	}
	if(memcmp(head, "UPS1", 4) || !rd_varint(&insize) || !rd_varint(&outsize)){
		sp_error("not a UPS file");
		return 0;
	}
	if(outsize > SP_MAX_ROM){ sp_error("the game would be over 32 MB"); return 0; }
	if(insize != romsize && !ask_wrong_version()) return 0;
	if(outsize > romsize) ps_zero(romsize, outsize);
	while(consumed() < end){
		if(!rd_varint(&skip)){ sp_error("the file is cut short"); return 0; }
		pos += skip;
		for(;;){
			if((c = rd()) < 0){ sp_error("the file is cut short"); return 0; }
			if(pos < outsize){
				u32 b = (pos < insize && pos < romsize) ? ps_get(pos) : 0;
				ps_put(pos, b ^ c);
			}
			pos++;
			if(c == 0) break;
		}
	}
	*newsize = outsize;
	return 1;
}

//---------------------------------------------------------------------------------
//Patch file for a game in the current folder. Returns SP_NONE, SP_IPS or SP_UPS.
u32 SP_find(const TCHAR *gamefilename, TCHAR *out)
{
	static const char *const ext[2] = { ".ips", ".ups" };
	u32 i;
	FILINFO fi;
	for(i = 0; i < 2; i++){
		strncpy(out, gamefilename, 100);
		out[99] = 0;
		char *dot = strrchr(out, '.');
		if(!dot) dot = out + strlen(out);
		if(dot + 5 > out + 100) return SP_NONE;
		strcpy(dot, ext[i]);
		if(f_stat(out, &fi) == FR_OK && !(fi.fattrib & AM_DIR)) return i ? SP_UPS : SP_IPS;
	}
	return SP_NONE;
}

//Applies the game's patch to PSRAM. *romsize is updated to the patched size.
//Returns 0 if there was no patch, 1 if it was applied, 2 on error (already shown).
u32 SP_apply(const TCHAR *dir, const TCHAR *gamefilename, u32 *romsize)
{
	TCHAR name[104];
	u32 type, ok, newsize = *romsize;
	f_chdir(dir);
	type = SP_find(gamefilename, name);
	if(type == SP_NONE) return 0;
	if(f_open(&sp_file, name, FA_READ) != FR_OK){
		sp_error("the file could not be opened");
		return 2;
	}
	sp_pos = sp_len = sp_read = 0;
	sp_total = f_size(&sp_file);
	sp_page = 0xFFFF;
	ok = (type == SP_IPS) ? apply_ips(*romsize, &newsize) : apply_ups(*romsize, &newsize);
	f_close(&sp_file);
	ps_done();
	if(!ok) return 2;
	*romsize = newsize;
	return 1;
}

//The add-on patcher's scan, done on the patched ROM in PSRAM instead of the file.
void SP_scan_addons(u32 romsize, BYTE savemode)
{
	u32 block, addr;
	u16 page;
	GBA_patch_init();
	addr = (romsize - 1) & 0xFFFE0000;
	SetPSRampage((addr >> 23) * 0x1000);
	dmaCopy((u8*)PSRAMBase_S98 + (addr & 0x7FFFFF), pReadCache, 0x20000);
	SetPSRampage(0);
	SetTrimSize(pReadCache, romsize, 0x20000, 0x0, savemode);
	for(block = 0; block < romsize; block += 0x20000){
		UI_progress("Patching", block, romsize);
		page = (block >> 23) * 0x1000;
		SetPSRampage(page);
		dmaCopy((u8*)PSRAMBase_S98 + (block & 0x7FFFFF), pReadCache, 0x20000);
		PatchInternal((u32*)pReadCache, 0x20000, block);
		dmaCopy(pReadCache, (u8*)PSRAMBase_S98 + (block & 0x7FFFFF), 0x20000);
		SetPSRampage(0);
	}
}
