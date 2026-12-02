//GBA hardware test ROM: checks the system and the cartridge (ROM, save chip, RTC)
//and lists PASS / FAIL / WARN / INFO for each test.
#ifndef HWTEST_H
#define HWTEST_H

#include <gba_base.h>

#define REG_WAITCNT (*(vu16*)0x04000204)
typedef unsigned long long u64;

//--- variant (patched into the ROM by build.py) --------------------------------
enum { SAVE_NONE, SAVE_SRAM, SAVE_EEPROM512, SAVE_EEPROM8K, SAVE_FLASH64, SAVE_FLASH128 };
typedef struct {
	char id[16];      //save ID string for emulators (SRAM_Vnnn, FLASH1M_Vnnn, ...)
	u32 save;         //SAVE_*
	u32 pattern_off;  //ROM offset of the test pattern
	u32 pattern_len;  //bytes
	u32 rom_size;     //size of the whole ROM file
} VARIANT;
extern const volatile VARIANT variant;

//--- results ---------------------------------------------------------------------
enum { R_PASS, R_FAIL, R_WARN, R_INFO, R_SKIP };
void result(u32 res, const char *name, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
void status(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

//--- timing ----------------------------------------------------------------------
extern volatile u32 frames;          //counted by the VBlank IRQ
void wait_frames(u32 n);
//Free-running cycle counter on timers 2+3 (F/1, cascaded): 16.78 MHz.
void cycles_start(void);
u32 cycles_now(void);
#define CYCLES_PER_MS   16777

//--- ROM test pattern (same function in build.py) ---------------------------------
static inline u32 pattern_word(u32 off)
{
	u32 h = off * 0x9E3779B1u;
	h ^= h >> 15;
	h *= 0x85EBCA77u;
	h ^= h >> 13;
	return h;
}

//--- test groups -------------------------------------------------------------------
void test_system(void);
void test_rom(void);
void test_save(void);
void test_rtc(void);

//Data that must survive a power cycle: checked before, written after the save tests.
#define KEEP_MAGIC 0x53544857   //"WHTS"

#endif
