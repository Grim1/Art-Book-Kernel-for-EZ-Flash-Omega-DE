//Save chip tests for the type this file was built for (variant.save).
//Each type also keeps a small record ("keep") that the next run checks, so turning
//the GBA off and on again tests that the cart really stores the save.
//Save memory is read from IWRAM code (GBATEK: SRAM/Flash reads from ROM code fail).
#include <gba.h>
#include <string.h>
#include "hwtest.h"

#undef SRAM
#define SRAM ((vu8*)0x0E000000)

static u32 keep_runs;      //run number read from the keep record (0 = none)

static void keep_result(u32 state, u32 runs)
{
	if(state == 0) result(R_INFO, "Save kept", "nothing from an earlier run (first run?)");
	else if(state == 1) result(R_PASS, "Save kept", "data from run %lu survived", runs);
	else result(R_FAIL, "Save kept", "record from run %lu is damaged", runs);
}

static u8 keep_byte(u32 runs, u32 i) { return (u8)(pattern_word(runs * 64 + i) >> 8); }

//---------------------------------------------------------------------------------
//SRAM / FRAM
#define SRAM_KEEP 0x7F00
#define KEEP_LEN  64

static u32 IWRAM_CODE sram_read32(u32 off)
{
	return SRAM[off] | (SRAM[off + 1] << 8) | (SRAM[off + 2] << 16) | (SRAM[off + 3] << 24);
}

static void IWRAM_CODE sram_write32(u32 off, u32 v)
{
	SRAM[off] = v; SRAM[off + 1] = v >> 8; SRAM[off + 2] = v >> 16; SRAM[off + 3] = v >> 24;
}

//state: 0 none, 1 good, 2 damaged
static u32 IWRAM_CODE sram_keep_check(u32 *runs)
{
	u32 i;
	if(sram_read32(SRAM_KEEP) != KEEP_MAGIC) return 0;
	*runs = sram_read32(SRAM_KEEP + 4);
	for(i = 8; i < KEEP_LEN; i++) if(SRAM[SRAM_KEEP + i] != keep_byte(*runs, i)) return 2;
	return 1;
}

static void IWRAM_CODE sram_keep_write(u32 runs)
{
	u32 i;
	sram_write32(SRAM_KEEP, KEEP_MAGIC);
	sram_write32(SRAM_KEEP + 4, runs);
	for(i = 8; i < KEEP_LEN; i++) SRAM[SRAM_KEEP + i] = keep_byte(runs, i);
}

static u32 IWRAM_CODE sram_fill(u32 size, u32 seed, u32 *bad_at, u32 *got)
{
	u32 o;
	for(o = 0; o < size; o++){
		if(o >= SRAM_KEEP && o < SRAM_KEEP + KEEP_LEN) continue;
		SRAM[o] = (u8)(pattern_word(o + seed) >> 16);
	}
	for(o = 0; o < size; o++){
		if(o >= SRAM_KEEP && o < SRAM_KEEP + KEEP_LEN) continue;
		u8 v = SRAM[o];
		if(v != (u8)(pattern_word(o + seed) >> 16)){ *bad_at = o; *got = v; return 1; }
	}
	return 0;
}

//1 = the 32K mirrors at 0x8000 like a real 32K chip, 0 = 64K of separate memory
static u32 IWRAM_CODE sram_mirrors(void)
{
	u8 a = SRAM[0x10], b = SRAM[0x8010];
	SRAM[0x10] = 0x11;
	SRAM[0x8010] = 0x22;
	u32 m = (SRAM[0x10] == 0x22);
	SRAM[0x8010] = b;
	SRAM[0x10] = a;
	return m;
}

//GBATEK: 16/32-bit reads return the byte repeated; a 16-bit store writes one byte.
static u32 IWRAM_CODE sram_lanes(u32 *what)
{
	SRAM[0x20] = 0x5A;
	u16 h = *(vu16*)0x0E000020;
	u32 w = *(vu32*)0x0E000020;
	*what = h;
	if(h != 0x5A5A || w != 0x5A5A5A5A) return 0;
	return 1;
}

static void test_sram(void)
{
	u32 runs = 0, bad = 0, got = 0, state;
	REG_WAITCNT = (REG_WAITCNT & ~3) | 3;
	state = sram_keep_check(&runs);
	keep_result(state, runs);
	keep_runs = state == 1 ? runs : 0;

	status("SRAM: write and read 32K");
	if(sram_fill(0x8000, 0, &bad, &got) || sram_fill(0x8000, 0x777, &bad, &got))
		result(R_FAIL, "SRAM 32K", "offset %04lX read %02lX", bad, got);
	else result(R_PASS, "SRAM 32K", "all bytes OK, 2 patterns");

	u32 m = sram_mirrors();
	result(m ? R_PASS : R_INFO, "SRAM size", m ? "32K, mirrored at 8000 like the real chip" : "64K window, no mirror (harmless)");
	u32 lane;
	if(sram_lanes(&lane)) result(R_PASS, "SRAM 16/32-bit", "reads repeat the byte like real SRAM");
	else result(R_WARN, "SRAM 16/32-bit", "16-bit read gave %04lX (want 5A5A)", lane);

	sram_keep_write(keep_runs + 1);
	result(R_INFO, "Save for next run", "run %lu written: turn off, wait, run again", keep_runs + 1);
}

//---------------------------------------------------------------------------------
//Flash 64K / 128K
static u32 flash_atmel, flash_big;

static void IWRAM_CODE flash_cmd(u8 c)
{
	SRAM[0x5555] = 0xAA;
	SRAM[0x2AAA] = 0x55;
	SRAM[0x5555] = c;
}

static u32 IWRAM_CODE flash_id(void)
{
	u32 i;
	flash_cmd(0x90);
	for(i = 0; i < 2000; i++) __asm__ volatile("");
	u32 id = SRAM[0] | (SRAM[1] << 8);
	flash_cmd(0xF0);
	SRAM[0] = 0xF0;        //Macronix needs a plain F0 too
	for(i = 0; i < 2000; i++) __asm__ volatile("");
	return id;
}

//Pause before reading back what was just written. A real chip is done once the polled
//byte matches; mGBA keeps the last-erased sector "busy" for a moment after any write.
static void IWRAM_CODE flash_settle(void)
{
	u32 t0 = cycles_now();
	while(cycles_now() - t0 < 2 * CYCLES_PER_MS);
}

static void IWRAM_CODE flash_bank(u32 b)
{
	if(!flash_big) return;
	flash_cmd(0xB0);
	SRAM[0] = b;
}

//Wait until addr reads want; returns cycles taken, or 0xFFFFFFFF on timeout.
static u32 IWRAM_CODE flash_wait(u32 off, u8 want, u32 timeout_ms)
{
	u32 t0 = cycles_now(), t;
	while(1){
		if(SRAM[off] == want) return cycles_now() - t0;
		t = cycles_now() - t0;
		if(t > timeout_ms * CYCLES_PER_MS){
			SRAM[0x5555] = 0xF0;
			return 0xFFFFFFFF;
		}
	}
}

static u32 IWRAM_CODE flash_erase_chip(void)
{
	flash_cmd(0x80);
	flash_cmd(0x10);
	return flash_wait(0, 0xFF, 4000);
}

static u32 IWRAM_CODE flash_erase_sector(u32 off)
{
	if(flash_atmel){      //Atmel has no sector erase: write 0xFF pages
		u32 p, i, t = 0;
		for(p = off; p < off + 0x1000; p += 128){
			REG_IME = 0;
			flash_cmd(0xA0);
			for(i = 0; i < 128; i++) SRAM[p + i] = 0xFF;
			REG_IME = 1;
			u32 w = flash_wait(p + 127, 0xFF, 40);
			if(w == 0xFFFFFFFF) return w;
			t += w;
		}
		return t;
	}
	flash_cmd(0x80);
	SRAM[0x5555] = 0xAA;
	SRAM[0x2AAA] = 0x55;
	SRAM[off] = 0x30;
	return flash_wait(off, 0xFF, 2000);
}

static u8 flash_data(u32 bank, u32 off, u32 seed) { return (u8)(pattern_word(bank * 0x10000 + off + seed) >> 8); }

//Programs a whole bank with the pattern. Returns 0 or 1 + the failing offset.
static u32 IWRAM_CODE flash_program_bank(u32 bank, u32 seed, u32 *max_cycles)
{
	u32 o, i;
	for(o = 0; o < 0x10000; ){
		if(flash_atmel){
			REG_IME = 0;
			flash_cmd(0xA0);
			for(i = 0; i < 128; i++) SRAM[o + i] = flash_data(bank, o + i, seed);
			REG_IME = 1;
			u32 t = flash_wait(o + 127, flash_data(bank, o + 127, seed), 40);
			if(t == 0xFFFFFFFF) return 1 + o;
			if(t > *max_cycles) *max_cycles = t;
			o += 128;
		}
		else{
			u8 v = flash_data(bank, o, seed);
			flash_cmd(0xA0);
			SRAM[o] = v;
			u32 t = flash_wait(o, v, 20);
			if(t == 0xFFFFFFFF) return 1 + o;
			if(t > *max_cycles) *max_cycles = t;
			o++;
		}
	}
	return 0;
}

static u32 IWRAM_CODE flash_verify_bank(u32 bank, u32 seed, u32 erased, u32 *got)
{
	u32 o;
	flash_settle();
	for(o = 0; o < 0x10000; o++){
		u8 v = SRAM[o], w = erased ? 0xFF : flash_data(bank, o, seed);
		if(v != w){ *got = v; return 1 + o; }
	}
	return 0;
}

//How many bytes in [off, off+len) are not FF; *first gets the first such byte.
static u32 IWRAM_CODE flash_count_not_ff(u32 off, u32 len, u32 *first)
{
	u32 i, n = 0;
	for(i = off; i < off + len; i++) if(SRAM[i] != 0xFF){ if(!n) *first = SRAM[i]; n++; }
	return n;
}

//Checks [off, off+len) still holds the pattern; returns 0 or 1 + the bad offset.
static u32 IWRAM_CODE flash_check_pattern(u32 off, u32 len, u32 *got)
{
	u32 i;
	for(i = off; i < off + len; i++) if(SRAM[i] != flash_data(0, i, 0)){ *got = SRAM[i]; return 1 + i; }
	return 0;
}

static u8 IWRAM_CODE flash_read(u32 off) { return SRAM[off]; }

#define FLASH_KEEP 0xFF00

static u32 IWRAM_CODE flash_keep_check(u32 *runs)
{
	u32 i;
	flash_bank(flash_big);
	u32 magic = SRAM[FLASH_KEEP] | (SRAM[FLASH_KEEP+1] << 8) | (SRAM[FLASH_KEEP+2] << 16) | (SRAM[FLASH_KEEP+3] << 24);
	if(magic != KEEP_MAGIC) return 0;
	*runs = SRAM[FLASH_KEEP+4] | (SRAM[FLASH_KEEP+5] << 8) | (SRAM[FLASH_KEEP+6] << 16) | (SRAM[FLASH_KEEP+7] << 24);
	for(i = 8; i < KEEP_LEN; i++) if(SRAM[FLASH_KEEP + i] != keep_byte(*runs, i)) return 2;
	return 1;
}

static u32 IWRAM_CODE flash_keep_write(u32 runs)
{
	u8 rec[KEEP_LEN];
	u32 i;
	rec[0] = (u8)KEEP_MAGIC; rec[1] = (u8)(KEEP_MAGIC >> 8); rec[2] = (u8)(KEEP_MAGIC >> 16); rec[3] = (u8)(KEEP_MAGIC >> 24);
	rec[4] = runs; rec[5] = runs >> 8; rec[6] = runs >> 16; rec[7] = runs >> 24;
	for(i = 8; i < KEEP_LEN; i++) rec[i] = keep_byte(runs, i);
	flash_bank(flash_big);
	if(flash_erase_sector(0xF000) == 0xFFFFFFFF) return 0;
	if(flash_atmel){
		REG_IME = 0;
		flash_cmd(0xA0);
		for(i = 0; i < 128; i++) SRAM[FLASH_KEEP + i] = i < KEEP_LEN ? rec[i] : 0xFF;
		REG_IME = 1;
		flash_wait(FLASH_KEEP + 127, 0xFF, 40);
	}
	else{
		for(i = 0; i < KEEP_LEN; i++){
			flash_cmd(0xA0);
			SRAM[FLASH_KEEP + i] = rec[i];
			if(flash_wait(FLASH_KEEP + i, rec[i], 20) == 0xFFFFFFFF) return 0;
		}
	}
	flash_settle();
	for(i = 0; i < KEEP_LEN; i++) if(SRAM[FLASH_KEEP + i] != rec[i]) return 0;
	return 1;
}

static const struct { u16 id; u8 big; const char *name; } flash_chips[] = {
	{ 0xD4BF, 0, "SST" }, { 0x1CC2, 0, "Macronix" }, { 0x1B32, 0, "Panasonic" }, { 0x3D1F, 0, "Atmel" },
	{ 0x1362, 1, "Sanyo" }, { 0x09C2, 1, "Macronix" },
};

static void test_flash(void)
{
	u32 i, bank, runs = 0, got = 0, bad, maxc = 0, t;
	u32 want_big = (variant.save == SAVE_FLASH128);
	REG_WAITCNT = (REG_WAITCNT & ~3) | 3;
	cycles_start();

	u32 id = flash_id();
	const char *name = 0;
	for(i = 0; i < sizeof(flash_chips) / sizeof(flash_chips[0]); i++)
		if(flash_chips[i].id == id){ name = flash_chips[i].name; flash_big = flash_chips[i].big; }
	flash_atmel = (id == 0x3D1F);
	if(!name){
		result(R_FAIL, "Flash ID", "%04lX: no flash chip answers (save type set right?)", id);
		return;
	}
	result(flash_big == want_big ? R_PASS : R_FAIL, "Flash ID", "%04lX %s %s", id, name, flash_big ? "128K" : "64K");
	flash_big = want_big;     //test what the game would use

	u32 state = flash_keep_check(&runs);
	keep_result(state, runs);
	keep_runs = state == 1 ? runs : 0;

	status("Flash: erase chip");
	t = flash_erase_chip();
	if(t == 0xFFFFFFFF){ result(R_FAIL, "Flash erase chip", "never finished (4 s)"); return; }
	bad = 0;
	for(bank = 0; bank <= flash_big && !bad; bank++){
		flash_bank(bank);
		bad = flash_verify_bank(bank, 0, 1, &got);
	}
	if(bad) result(R_FAIL, "Flash erase chip", "bank %lu offset %04lX reads %02lX", bank - 1, bad - 1, got);
	else result(R_PASS, "Flash erase chip", "all FF, took %lu ms", t / CYCLES_PER_MS);

	for(bank = 0; bank <= flash_big; bank++){
		status("Flash: write bank %lu", bank);
		flash_bank(bank);
		bad = flash_program_bank(bank, 0, &maxc);
		if(bad){ result(R_FAIL, "Flash write", "bank %lu offset %04lX timed out", bank, bad - 1); return; }
	}
	bad = 0;
	for(bank = 0; bank <= flash_big && !bad; bank++){       //read back after all banks are written
		flash_bank(bank);
		bad = flash_verify_bank(bank, 0, 0, &got);
	}
	if(bad) result(R_FAIL, "Flash write", "bank %lu offset %04lX reads %02lX", bank - 1, bad - 1, got);
	else result(R_PASS, "Flash write", "%luK OK, slowest byte %lu us", (flash_big + 1) * 64, maxc * 1000 / CYCLES_PER_MS);
	if(flash_big) result(R_PASS, "Flash banks", "bank 0 and 1 hold different data");

	//erase one sector and check its neighbours are untouched
	flash_bank(0);
	u8 before = flash_read(0x1000);
	t = flash_erase_sector(0x1000);
	u32 ok = (t != 0xFFFFFFFF), late = 0;
	if(ok){
		//a real chip is done when the polled byte reads FF; check the whole sector agrees,
		//and if not, keep looking for up to a second to see whether it is just slow
		u32 t0 = cycles_now(), notff = 0;
		do{
			notff = flash_count_not_ff(0x1000, 0x1000, &got);
			if(!notff) break;
			late = (cycles_now() - t0) / CYCLES_PER_MS + 1;
		}while(late < 1000);
		if(notff){
			result(R_WARN, "Flash erase sector", "not erased after 1 s: %lu of 4096 bytes not FF (first %02lX, was %02X)",
			       notff, got, before);
			ok = 2;
		}
	}
	if(ok == 1){
		bad = flash_check_pattern(0x0000, 0x1000, &got);
		if(!bad) bad = flash_check_pattern(0x2000, 0x1000, &got);
		if(bad){ ok = 0; bad--; }
	}
	if(t == 0xFFFFFFFF) result(R_FAIL, "Flash erase sector", "never finished (2 s)");
	else if(ok == 2);
	else if(!ok) result(R_FAIL, "Flash erase sector", "neighbour %04lX changed to %02lX", bad, got);
	else if(late) result(R_WARN, "Flash erase sector", "status said done, but the data took %lu ms more", late);
	else result(R_PASS, "Flash erase sector", "only that 4K erased, took %lu ms", t / CYCLES_PER_MS);

	//programming can only clear bits: F0 then 0F gives 00 on a real chip
	if(!flash_atmel){
		flash_cmd(0xA0); SRAM[0x1800] = 0xF0; flash_wait(0x1800, 0xF0, 20);
		flash_cmd(0xA0); SRAM[0x1800] = 0x0F; flash_wait(0x1800, 0x00, 20);
		flash_settle();
		u8 v = flash_read(0x1800);
		result(v == 0x00 ? R_PASS : R_INFO, "Flash rewrite", v == 0x00 ? "only clears bits, like a real chip" : "byte stored as is (%02X; real chip 00). Games don't rely on it", v);
	}

	if(flash_keep_write(keep_runs + 1)) result(R_INFO, "Save for next run", "run %lu written: turn off, wait, run again", keep_runs + 1);
	else result(R_FAIL, "Save for next run", "could not write the record");
	flash_bank(0);
}

//---------------------------------------------------------------------------------
//EEPROM: a serial chip on ROM data bit 0, driven by DMA3 bitstreams.
//Games up to 16 MB use 0x0D000000, bigger ones 0x0DFFFF00 (the EEPROM_V12x libraries).
static u32 EEPROM = 0x0D000000;
static u16 ee_bits[82] EWRAM_BSS;
static u32 ee_addr_bits;

static void ee_dma(u32 src, u32 dst, u32 n)
{
	REG_IME = 0;
	REG_DMA3SAD = src;
	REG_DMA3DAD = dst;
	REG_DMA3CNT = DMA_ENABLE | DMA16 | n;
	while(REG_DMA3CNT & DMA_ENABLE);
	REG_IME = 1;
}

static u32 ee_put(u32 pos, u32 value, u32 nbits)
{
	while(nbits--) ee_bits[pos++] = (value >> nbits) & 1;
	return pos;
}

static void ee_read(u32 block, u8 out[8])
{
	u32 n = ee_put(0, 3, 2), i, j;
	n = ee_put(n, block, ee_addr_bits);
	n = ee_put(n, 0, 1);
	ee_dma((u32)ee_bits, EEPROM, n);
	ee_dma(EEPROM, (u32)ee_bits, 68);
	for(i = 0; i < 8; i++){
		u8 b = 0;
		for(j = 0; j < 8; j++) b = (b << 1) | (ee_bits[4 + i * 8 + j] & 1);
		out[i] = b;
	}
}

//Returns the cycles until the chip was ready again, or 0xFFFFFFFF on timeout.
static u32 ee_write(u32 block, const u8 in[8])
{
	u32 n = ee_put(0, 2, 2), i;
	n = ee_put(n, block, ee_addr_bits);
	for(i = 0; i < 8; i++) n = ee_put(n, in[i], 8);
	n = ee_put(n, 0, 1);
	ee_dma((u32)ee_bits, EEPROM, n);
	u32 t0 = cycles_now();
	while(!(*(vu16*)EEPROM & 1))
		if(cycles_now() - t0 > 20 * CYCLES_PER_MS) return 0xFFFFFFFF;
	return cycles_now() - t0;
}

static void ee_block_data(u32 block, u32 seed, u8 d[8])
{
	u32 a = pattern_word(block * 2 + seed), b = pattern_word(block * 2 + 1 + seed), i;
	for(i = 0; i < 4; i++){ d[i] = a >> (i * 8); d[4 + i] = b >> (i * 8); }
}

static void test_eeprom(void)
{
	u32 blocks = (variant.save == SAVE_EEPROM8K) ? 1024 : 64;
	u32 keep = blocks - 1, b, runs = 0, maxc = 0, total = 0, t;
	u8 d[8], w[8];
	ee_addr_bits = (variant.save == SAVE_EEPROM8K) ? 14 : 6;
	REG_WAITCNT = (REG_WAITCNT & ~0x0700) | 0x0300;     //WS2 8,8
	cycles_start();

	//find where the chip answers: a write must end with the ready bit going to 1
	static const u32 bases[2] = { 0x0D000000, 0x0DFFFF00 };
	u8 probe[8];
	for(b = 0; b < 2; b++){
		EEPROM = bases[b];
		ee_read(keep, probe);            //write back what is there, so the keep record survives
		if(ee_write(keep, probe) != 0xFFFFFFFF) break;
	}
	if(b == 2){
		result(R_FAIL, "EEPROM", "no answer at 0D000000 or 0DFFFF00 (save type set right?)");
		return;
	}
	result(b == 0 ? R_PASS : R_WARN, "EEPROM address", b == 0 ? "answers at 0D000000 like a real cart" :
	       "only at 0DFFFF00 (real 4 MB carts answer at 0D000000 too)");

	//keep record: magic + run number in the last block
	ee_read(keep, d);
	u32 magic = d[0] | (d[1] << 8) | (d[2] << 16) | (d[3] << 24);
	runs = d[4] | (d[5] << 8) | (d[6] << 16) | (d[7] << 24);
	keep_result(magic == KEEP_MAGIC ? 1 : 0, runs);
	keep_runs = magic == KEEP_MAGIC ? runs : 0;

	status("EEPROM: write %lu blocks", keep);
	for(b = 0; b < keep; b++){
		ee_block_data(b, 0, w);
		t = ee_write(b, w);
		if(t == 0xFFFFFFFF){ result(R_FAIL, "EEPROM write", "block %lu never became ready", b); return; }
		if(t > maxc) maxc = t;
		total += t;
	}
	for(b = 0; b < keep; b++){
		ee_block_data(b, 0, w);
		ee_read(b, d);
		if(memcmp(d, w, 8)) break;
	}
	if(b < keep) result(R_FAIL, "EEPROM data", "block %lu reads %02X%02X%02X%02X.. want %02X%02X%02X%02X..",
	                    b, d[0], d[1], d[2], d[3], w[0], w[1], w[2], w[3]);
	else result(R_PASS, "EEPROM data", "%lu blocks OK, no overlap (%lu address bits)", keep, ee_addr_bits);
	result(R_INFO, "EEPROM timing", "write avg %lu us, slowest %lu us", total / keep * 1000 / CYCLES_PER_MS, maxc * 1000 / CYCLES_PER_MS);

	u32 r = keep_runs + 1;
	w[0] = (u8)KEEP_MAGIC; w[1] = (u8)(KEEP_MAGIC >> 8); w[2] = (u8)(KEEP_MAGIC >> 16); w[3] = (u8)(KEEP_MAGIC >> 24);
	w[4] = r; w[5] = r >> 8; w[6] = r >> 16; w[7] = r >> 24;
	ee_write(keep, w);
	ee_read(keep, d);
	if(memcmp(d, w, 8)) result(R_FAIL, "Save for next run", "could not write the record");
	else result(R_INFO, "Save for next run", "run %lu written: turn off, wait, run again", r);
}

//---------------------------------------------------------------------------------
void test_save(void)
{
	u16 old = REG_WAITCNT;
	switch(variant.save){
		case SAVE_SRAM: test_sram(); break;
		case SAVE_FLASH64: case SAVE_FLASH128: test_flash(); break;
		case SAVE_EEPROM512: case SAVE_EEPROM8K: test_eeprom(); break;
		default: result(R_SKIP, "Save", "this file has no save type (use hwtest_sram etc.)"); break;
	}
	REG_WAITCNT = old;
}
