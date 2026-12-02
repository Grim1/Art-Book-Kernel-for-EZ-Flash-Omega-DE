//Cartridge ROM tests: a known pattern is read back at several wait-state settings,
//with CPU word/halfword/byte reads, DMA3, random access and the WS1/WS2 mirrors.
//The read loops run from IWRAM so a bad ROM read shows up as wrong data, not a crash.
#include <gba.h>
#include <string.h>
#include "hwtest.h"

#define ROM ((u32)0x08000000)
#define DMA_BUF ((u32*)0x02020000)    //EWRAM, 16K
#define DMA_CHUNK 0x4000

typedef struct { u32 bad, first, got, want; } ERR;

static void IWRAM_CODE err_add(ERR *e, u32 addr, u32 got, u32 want)
{
	if(!e->bad){ e->first = addr; e->got = got; e->want = want; }
	e->bad++;
}

static void IWRAM_CODE read_words(u32 base, u32 off, u32 len, ERR *e)
{
	u32 o;
	for(o = off; o < off + len; o += 4){
		u32 v = *(vu32*)(base + o), w = pattern_word(o);
		if(v != w) err_add(e, base + o, v, w);
	}
}

static void IWRAM_CODE read_halves(u32 base, u32 off, u32 len, ERR *e)
{
	u32 o;
	for(o = off; o < off + len; o += 2){
		u32 v = *(vu16*)(base + o), w = (pattern_word(o & ~3) >> ((o & 2) * 8)) & 0xFFFF;
		if(v != w) err_add(e, base + o, v, w);
	}
}

static void IWRAM_CODE read_bytes(u32 base, u32 off, u32 len, ERR *e)
{
	u32 o;
	for(o = off; o < off + len; o++){
		u32 v = *(vu8*)(base + o), w = (pattern_word(o & ~3) >> ((o & 3) * 8)) & 0xFF;
		if(v != w) err_add(e, base + o, v, w);
	}
}

static void IWRAM_CODE read_random(u32 base, u32 off, u32 len, u32 count, ERR *e)
{
	u32 i;
	for(i = 0; i < count; i++){
		u32 o = off + ((u32)(((u64)pattern_word(i * 7 + 1) * len) >> 32) & ~3);   //no divide: libgcc is in ROM
		u32 v = *(vu32*)(base + o), w = pattern_word(o);
		if(v != w) err_add(e, base + o, v, w);
	}
}

static void IWRAM_CODE read_dma(u32 base, u32 off, u32 len, ERR *e)
{
	u32 o, i;
	for(o = off; o < off + len; o += DMA_CHUNK){
		u32 n = (off + len - o < DMA_CHUNK) ? off + len - o : DMA_CHUNK;
		REG_DMA3SAD = base + o;
		REG_DMA3DAD = (u32)DMA_BUF;
		REG_DMA3CNT = DMA_ENABLE | DMA32 | (n / 4);
		for(i = 0; i < n / 4; i++){
			u32 w = pattern_word(o + i * 4);
			if(DMA_BUF[i] != w) err_add(e, base + o + i * 4, DMA_BUF[i], w);
		}
	}
}

//All the reads at one WAITCNT value; returns the time the word pass took in cycles.
static u32 IWRAM_CODE run_setting(u16 waitcnt, u32 off, u32 len, ERR *e)
{
	u16 old = REG_WAITCNT;
	u32 t0, t1;
	REG_IME = 0;                //no interrupt code (in ROM) while the wait states are odd
	REG_WAITCNT = waitcnt;
	t0 = cycles_now();
	read_words(ROM, off, len, e);
	t1 = cycles_now();
	read_halves(ROM, off, len < 0x40000 ? len : 0x40000, e);
	read_bytes(ROM, off, len < 0x10000 ? len : 0x10000, e);
	read_random(ROM, off, len, 0x8000, e);
	read_dma(ROM, off, len, e);
	REG_WAITCNT = old;
	REG_IME = 1;
	return t1 - t0;
}

//A function in ROM to run at each setting: executing from the cart is a test too.
static u32 __attribute__((noinline)) rom_code_sum(u32 n)
{
	u32 s = 0, i;
	for(i = 0; i < n; i++) s = (s << 3) ^ (s >> 29) ^ (i * 2654435761u);
	return s;
}

static u32 IWRAM_CODE run_code(u16 waitcnt, u32 *ref)
{
	u16 old = REG_WAITCNT;
	REG_IME = 0;
	REG_WAITCNT = waitcnt;
	u32 s = rom_code_sum(20000);
	REG_WAITCNT = old;
	REG_IME = 1;
	return s == *ref;
}

//---------------------------------------------------------------------------------
static const struct { u16 waitcnt; u8 must; const char *name; } settings[] = {
	{ 0x0000, 1, "ROM 4/2 (boot)" },
	{ 0x0014, 1, "ROM 3/1" },
	{ 0x4014, 1, "ROM 3/1 prefetch" },
	{ 0x4317, 1, "ROM 4317 (games)" },
	{ 0x4018, 0, "ROM 2/1 prefetch" },
};

static void beyond_end(void)
{
	u32 size = variant.rom_size, i;
	u16 v[8];
	if(!size || size >= 0x2000000) return;
	for(i = 0; i < 8; i++) v[i] = *(vu16*)(ROM + size + i * 2);
	u32 openbus = 1, ff = 1, zero = 1;
	for(i = 0; i < 8; i++){
		if(v[i] != (u16)((size + i * 2) / 2)) openbus = 0;
		if(v[i] != 0xFFFF) ff = 0;
		if(v[i] != 0) zero = 0;
	}
	const char *what = openbus ? "address/2 like a real cart" : ff ? "all FFFF" : zero ? "all 0000" : "leftover data";
	result(R_INFO, "Past ROM end", "%s (%04X %04X %04X %04X)", what, v[0], v[1], v[2], v[3]);
}

void test_rom(void)
{
	u32 off = variant.pattern_off, len = variant.pattern_len, i;
	ERR e;
	if(!len){ result(R_SKIP, "ROM", "no test pattern in this file"); return; }

	char title[13];
	memcpy(title, (void*)(ROM + 0xA0), 12);
	title[12] = 0;
	result(R_INFO, "ROM header", "%s %.4s, %lu KB file", title, (char*)(ROM + 0xAC), variant.rom_size >> 10);

	cycles_start();
	u32 ref = rom_code_sum(20000);   //at the safe setting
	for(i = 0; i < sizeof(settings) / sizeof(settings[0]); i++){
		status("ROM reads: %s", settings[i].name);
		memset(&e, 0, sizeof(e));
		u32 t = run_setting(settings[i].waitcnt, off, len, &e);
		u32 code_ok = run_code(settings[i].waitcnt, &ref);
		u32 kbs = t ? (u32)((u64)len * 16777 / t) : 0;    //KB/s: bytes / (t / 16.78M) / 1024
		if(e.bad)
			result(settings[i].must ? R_FAIL : R_WARN, settings[i].name, "%lu bad, first %08lX read %08lX want %08lX",
			       e.bad, e.first, e.got, e.want);
		else if(!code_ok)
			result(settings[i].must ? R_FAIL : R_WARN, settings[i].name, "data OK, but code run from ROM went wrong");
		else
			result(R_PASS, settings[i].name, "%luK OK, %lu KB/s", len >> 10, kbs);
	}

	//the same ROM at the WS1 and WS2 addresses
	status("ROM mirrors");
	memset(&e, 0, sizeof(e));
	read_words(0x0A000000, off, 0x40000, &e);
	read_words(0x0C000000, off, 0x40000, &e);
	if(e.bad) result(R_FAIL, "ROM WS1/WS2", "%lu bad, first %08lX read %08lX", e.bad, e.first, e.got);
	else result(R_PASS, "ROM WS1/WS2", "0A000000 and 0C000000 match");

	beyond_end();
}
