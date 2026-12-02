//System tests: BIOS, memory, timers, DMA and interrupts. These check the console
//(and this test ROM), so a failure here means the other results can't be trusted.
#include <gba.h>
#include <string.h>
#include "hwtest.h"

extern u8 __iheap_start[];    //end of everything the linker put in IWRAM (.data comes after .bss)

//---------------------------------------------------------------------------------
static u32 bios_checksum(void)
{
	register u32 r0 __asm__("r0");
	#ifdef __thumb__
	__asm__ volatile("swi 0x0D" : "=r"(r0) :: "r1", "r2", "r3", "memory");
#else
	__asm__ volatile("swi 0x0D0000" : "=r"(r0) :: "r1", "r2", "r3", "memory");   //ARM: number in bits 16-23
#endif
	return r0;
}

static void t_bios(void)
{
	u32 c = bios_checksum();
	if(c == 0xBAAE187F) result(R_PASS, "BIOS", "GBA BIOS, checksum %08lX", c);
	else if(c == 0xBAAE1880) result(R_INFO, "BIOS", "DS BIOS (%08lX): DS / emulator", c);
	else result(R_WARN, "BIOS", "Unknown BIOS checksum %08lX", c);
}

//---------------------------------------------------------------------------------
//Writes three patterns over [start, end) word by word and reads them back.
//Returns 0 when all good, otherwise the first bad address (and what was read).
static u32 ram_test(vu32 *start, vu32 *end, u32 *got, u32 *want, u32 bytes)
{
	static const u32 seeds[3] = { 0x00000000, 0xFFFFFFFF, 0x12345678 };
	u32 s, n = end - start, i;
	for(s = 0; s < 3; s++){
		for(i = 0; i < n; i++) start[i] = pattern_word(i * 4 + s) ^ seeds[s];
		for(i = 0; i < n; i++){
			u32 v = start[i], w = pattern_word(i * 4 + s) ^ seeds[s];
			if(v != w){ *got = v; *want = w; return (u32)&start[i]; }
		}
	}
	if(!bytes) return 0;
	//halfword and byte stores
	vu16 *h = (vu16*)start;
	vu8 *b = (vu8*)start;
	start[0] = 0; start[1] = 0;
	h[1] = 0xBEEF;
	b[4] = 0x5A; b[7] = 0xA5;
	if(start[0] != 0xBEEF0000 || start[1] != 0xA500005A){ *got = start[0]; *want = 0xBEEF0000; return (u32)start; }
	return 0;
}

static void t_ram(const char *name, u32 start, u32 end, u32 mirror)
{
	u32 got = 0, want = 0;
	u32 bad = ram_test((vu32*)start, (vu32*)end, &got, &want, 1);
	if(bad){ result(R_FAIL, name, "%08lX read %08lX want %08lX", bad, got, want); return; }
	if(mirror){
		vu32 *a = (vu32*)start, *m = (vu32*)(start + mirror);
		*a = 0xC0FFEE11;
		u32 v = *m;
		if(v != 0xC0FFEE11){ result(R_FAIL, name, "OK, but mirror at +%lX reads %08lX", mirror, v); return; }
	}
	result(R_PASS, name, "%luK OK%s", (end - start) >> 10, mirror ? ", mirror OK" : "");
}

static void t_video_mem(void)
{
	u32 got, want, bad;
	//VRAM below the mode 3 screen is free: 0x06012C00..0x06017FFF
	bad = ram_test((vu32*)0x06012C00, (vu32*)0x06018000, &got, &want, 0);
	if(!bad){
		vu16 *a = (vu16*)0x06014000, *m = (vu16*)0x0601C000;   //0x18000-0x1FFFF mirrors 0x10000-0x17FFF
		*a = 0x1234;
		if(*m != 0x1234) bad = 1;
	}
	if(bad > 1) result(R_FAIL, "VRAM", "%08lX read %08lX want %08lX", bad, got, want);
	else result(bad ? R_WARN : R_PASS, "VRAM", bad ? "OK, mirror differs" : "OK, mirror OK");

	//palette and OAM aren't used in mode 3
	bad = ram_test((vu32*)0x05000000, (vu32*)0x05000400, &got, &want, 0);
	result(bad ? R_FAIL : R_PASS, "Palette RAM", bad ? "read %08lX want %08lX" : "1K OK", got, want);
	vu16 *pal = (vu16*)0x05000000;
	*pal = 0;
	*(vu8*)0x05000000 = 0x3C;     //byte writes go to both halves
	if(*pal != 0x3C3C) result(R_WARN, "Palette byte", "byte write gave %04X", *pal);
	bad = ram_test((vu32*)0x07000000, (vu32*)0x07000400, &got, &want, 0);
	result(bad ? R_FAIL : R_PASS, "OAM", bad ? "read %08lX want %08lX" : "1K OK", got, want);
	vu16 *oam = (vu16*)0x07000000;
	*oam = 0x1111;
	*(vu8*)0x07000000 = 0x22;     //byte writes are ignored
	if(*oam != 0x1111) result(R_WARN, "OAM byte", "byte write changed it to %04X", *oam);
	memset((void*)0x07000000, 0, 0x400);
	*(vu16*)0x07000000 = 0x0200;  //hide sprite 0 (not that mode 3 shows it)
}

//---------------------------------------------------------------------------------
static void t_timers(void)
{
	//prescaler 1024 against 60 frames: 60 * 280896 / 1024 = 16458.75
	REG_TM0CNT_H = 0;
	VBlankIntrWait();
	REG_TM0CNT_L = 0;
	REG_TM0CNT_H = TIMER_START | 3;
	wait_frames(60);
	u32 t = REG_TM0CNT_L;
	REG_TM0CNT_H = 0;
	result((t >= 16455 && t <= 16462) ? R_PASS : R_FAIL, "Timer F/1024", "60 frames = %lu (want 16458)", t);

	//prescaler 64 against 4 frames: 17556
	VBlankIntrWait();
	REG_TM0CNT_L = 0;
	REG_TM0CNT_H = TIMER_START | 1;
	wait_frames(4);
	t = REG_TM0CNT_L;
	REG_TM0CNT_H = 0;
	result((t >= 17550 && t <= 17562) ? R_PASS : R_FAIL, "Timer F/64", "4 frames = %lu (want 17556)", t);

	//cascade: timer 0 overflows every 256 clocks, timer 1 counts them. 1 frame = 1097.25
	VBlankIntrWait();
	REG_TM1CNT_H = 0;
	REG_TM1CNT_L = 0;
	REG_TM0CNT_L = 0xFF00;
	REG_TM1CNT_H = TIMER_START | TIMER_COUNT;
	REG_TM0CNT_H = TIMER_START;
	wait_frames(1);
	t = REG_TM1CNT_L;
	REG_TM0CNT_H = 0;
	REG_TM1CNT_H = 0;
	result((t >= 1094 && t <= 1100) ? R_PASS : R_FAIL, "Timer cascade", "1 frame = %lu (want 1097)", t);
}

//---------------------------------------------------------------------------------
static volatile u32 irq_count, irq_extra;
static void count_irq(void) { irq_count++; }
static void vcount_irq(void) { irq_count++; irq_extra = REG_VCOUNT; }

static void t_irqs(void)
{
	u32 n;
	//timer overflow IRQ: every 16384 clocks -> 10 frames = 171.4
	irq_count = 0;
	irqSet(IRQ_TIMER0, count_irq);
	irqEnable(IRQ_TIMER0);
	VBlankIntrWait();
	REG_TM0CNT_L = 0x10000 - 0x4000;
	REG_TM0CNT_H = TIMER_START | TIMER_IRQ;
	wait_frames(10);
	REG_TM0CNT_H = 0;
	irqDisable(IRQ_TIMER0);
	n = irq_count;
	result((n >= 170 && n <= 173) ? R_PASS : R_FAIL, "Timer IRQ", "10 frames = %lu IRQs (want 171)", n);

	//HBlank IRQ: one per line
	irq_count = 0;
	irqSet(IRQ_HBLANK, count_irq);
	VBlankIntrWait();
	irqEnable(IRQ_HBLANK);
	wait_frames(1);
	irqDisable(IRQ_HBLANK);
	n = irq_count;
	result((n == 228 || n == 160 || n == 227 || n == 229) ? R_PASS : R_FAIL, "HBlank IRQ", "%lu per frame", n);

	//V-count IRQ at line 100
	irq_count = 0;
	irq_extra = 0;
	irqSet(IRQ_VCOUNT, vcount_irq);
	REG_DISPSTAT = (REG_DISPSTAT & 0xFF) | (100 << 8);
	irqEnable(IRQ_VCOUNT);
	wait_frames(5);
	irqDisable(IRQ_VCOUNT);
	n = irq_count;
	result((n >= 4 && n <= 6 && irq_extra == 100) ? R_PASS : R_FAIL, "V-count IRQ", "%lu in 5 frames, at line %lu", n, irq_extra);

	//DMA end IRQ
	static u32 src[64], dst[64];
	irq_count = 0;
	irqSet(IRQ_DMA3, count_irq);
	irqEnable(IRQ_DMA3);
	REG_DMA3SAD = (u32)src;
	REG_DMA3DAD = (u32)dst;
	REG_DMA3CNT = DMA_ENABLE | DMA32 | DMA_IRQ | 64;
	wait_frames(1);
	irqDisable(IRQ_DMA3);
	result(irq_count == 1 ? R_PASS : R_FAIL, "DMA IRQ", "%lu IRQ (want 1)", irq_count);
}

//---------------------------------------------------------------------------------
static void t_dma(void)
{
	static u32 src[256];
	u32 *dst = (u32*)0x02030000;
	u32 i, bad = 0;
	for(i = 0; i < 256; i++) src[i] = pattern_word(i * 4);

	//DMA3 32-bit IWRAM -> EWRAM
	memset(dst, 0, 1024);
	REG_DMA3SAD = (u32)src; REG_DMA3DAD = (u32)dst;
	REG_DMA3CNT = DMA_ENABLE | DMA32 | 256;
	for(i = 0; i < 256; i++) if(dst[i] != src[i]) bad++;
	//DMA0 16-bit
	memset(dst, 0, 1024);
	REG_DMA0SAD = (u32)src; REG_DMA0DAD = (u32)dst;
	REG_DMA0CNT = DMA_ENABLE | DMA16 | 512;
	for(i = 0; i < 256; i++) if(dst[i] != src[i]) bad++;
	//fixed source fill
	REG_DMA3SAD = (u32)&src[5]; REG_DMA3DAD = (u32)dst;
	REG_DMA3CNT = DMA_ENABLE | DMA32 | DMA_SRC_FIXED | 256;
	for(i = 0; i < 256; i++) if(dst[i] != src[5]) bad++;
	//decrementing destination
	REG_DMA3SAD = (u32)src; REG_DMA3DAD = (u32)&dst[255];
	REG_DMA3CNT = DMA_ENABLE | DMA32 | DMA_DST_DEC | 256;
	for(i = 0; i < 256; i++) if(dst[255 - i] != src[i]) bad++;
	result(bad ? R_FAIL : R_PASS, "DMA copy", bad ? "%lu words wrong" : "DMA0/3, 16/32-bit, fixed, dec OK", bad);

	//VBlank-started DMA waits for the VBlank
	VBlankIntrWait();
	memset(dst, 0, 1024);
	REG_DMA1SAD = (u32)src; REG_DMA1DAD = (u32)dst;
	REG_DMA1CNT = DMA_ENABLE | DMA32 | DMA_VBLANK | 16;
	u32 early = dst[0];
	VBlankIntrWait();
	u32 late = dst[0];
	result((early == 0 && late == src[0]) ? R_PASS : R_FAIL, "DMA at VBlank", "%s", early ? "ran too early" : (late == src[0] ? "ran at VBlank" : "never ran"));

	//HBlank DMA: one transfer per line, count them over a frame
	static vu16 counter_src[1] = { 0 };
	vu16 *hbuf = (vu16*)0x02030000;
	memset((void*)hbuf, 0xFF, 1024);
	VBlankIntrWait();
	REG_DMA0SAD = (u32)counter_src; REG_DMA0DAD = (u32)hbuf;
	REG_DMA0CNT = DMA_ENABLE | DMA16 | DMA_HBLANK | DMA_REPEAT | DMA_SRC_FIXED | 1;
	wait_frames(1);
	REG_DMA0CNT = 0;
	for(i = 0; i < 512 && hbuf[i] == 0; i++);
	result((i == 160 || i == 228) ? R_PASS : R_INFO, "DMA at HBlank", "%lu transfers per frame", i);
}

//---------------------------------------------------------------------------------
void test_system(void)
{
	u32 iw = ((u32)__iheap_start + 0x3FF) & ~0x3FF;
	status("Testing the console...");
	t_bios();
	if(iw < 0x03006000) t_ram("IWRAM", iw, 0x03007000, 0x8000);
	else result(R_SKIP, "IWRAM", "no free IWRAM to test");
	t_ram("EWRAM", 0x02010000, 0x02040000, 0x40000);
	t_video_mem();
	t_timers();
	t_irqs();
	t_dma();
	if(REG_IF & IRQ_GAMEPAK) result(R_WARN, "Game Pak IRQ", "cart IRQ line fired during the tests");
}
