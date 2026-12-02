//Real-time clock (Seiko S-3511 on the cart's GPIO port at 0x080000C4).
//Only reads the clock: the time you set stays as it is.
//Commands go MSB first (0110 ccc r), data LSB first - the same as the kernel's RTC.c.
#include <gba.h>
#include "hwtest.h"

#define GPIO_DATA ((vu16*)0x080000C4)
#define GPIO_DIR  ((vu16*)0x080000C6)
#define GPIO_CTRL ((vu16*)0x080000C8)
#define CMD_READ(x)  (((x) << 1) | 0x61)

static void rtc_cmd(int v)
{
	int l;
	v <<= 1;
	for(l = 7; l >= 0; l--){
		u16 b = (v >> l) & 2;
		*GPIO_DATA = b | 4; *GPIO_DATA = b | 4; *GPIO_DATA = b | 4;
		*GPIO_DATA = b | 5;
	}
}

static int rtc_byte(void)
{
	int j, l, v = 0;
	for(l = 0; l < 8; l++){
		for(j = 0; j < 5; j++) *GPIO_DATA = 4;
		*GPIO_DATA = 5;
		u16 b = *GPIO_DATA;
		v |= (b & 2) << l;
	}
	return v >> 1;
}

static void rtc_read(u32 cmd, u8 *out, u32 n)
{
	u32 i;
	*GPIO_DATA = 1;
	*GPIO_DIR = 7;
	*GPIO_DATA = 1;
	*GPIO_DATA = 5;
	rtc_cmd(CMD_READ(cmd));
	*GPIO_DIR = 5;
	for(i = 0; i < n; i++) out[i] = rtc_byte();
	*GPIO_DATA = 1;
}

static u32 bcd_ok(u8 v, u32 max) { return (v & 0xF) <= 9 && (v >> 4) <= 9 && ((v >> 4) * 10 + (v & 0xF)) <= max; }
static u32 bcd(u8 v) { return (v >> 4) * 10 + (v & 0xF); }

static u32 valid_datetime(const u8 *d)
{
	return bcd_ok(d[0], 99) && bcd_ok(d[1], 12) && bcd(d[1]) >= 1 && bcd_ok(d[2], 31) && bcd(d[2]) >= 1 &&
	       d[3] <= 6 && bcd_ok(d[4] & 0x3F, 23) && bcd_ok(d[5], 59) && bcd_ok(d[6], 59);
}

static u32 day_seconds(const u8 *t)   //t = hour, minute, second
{
	return bcd(t[0] & 0x3F) * 3600 + bcd(t[1]) * 60 + bcd(t[2]);
}

void test_rtc(void)
{
	u8 st, d[7], d2[7], t[3];
	status("Real-time clock");
	*GPIO_CTRL = 1;

	rtc_read(1, &st, 1);
	rtc_read(2, d, 7);
	if(!valid_datetime(d)){
		u32 same = 1, i;
		for(i = 1; i < 7; i++) if(d[i] != d[0]) same = 0;
		if(same) result(R_WARN, "RTC", "no clock answers (Game clock (RTC) off in Settings?)");
		else result(R_FAIL, "RTC", "bad date/time %02X%02X%02X %02X:%02X:%02X", d[0], d[1], d[2], d[4], d[5], d[6]);
		*GPIO_CTRL = 0;
		return;
	}
	result(R_PASS, "RTC date/time", "20%02X-%02X-%02X %02X:%02X:%02X day %u",
	       d[0], d[1], d[2], d[4] & 0x3F, d[5], d[6], d[3]);
	result((st & 0x40) ? R_PASS : R_WARN, "RTC status", "%02X: %s%s", st,
	       (st & 0x40) ? "24-hour mode" : "12-hour mode (games expect 24)",
	       (st & 0x80) ? ", power was lost" : "");

	//time-only command agrees with date/time
	rtc_read(3, t, 3);
	u32 a = day_seconds(&d[4]), b = day_seconds(t);
	result((b >= a && b <= a + 1) || (a > 86398) ? R_PASS : R_FAIL, "RTC time read", "time %02X:%02X:%02X", t[0] & 0x3F, t[1], t[2]);

	//it ticks: about 2.2 seconds later it should be 2 or 3 seconds on
	wait_frames(132);
	rtc_read(2, d2, 7);
	u32 c = day_seconds(&d2[4]);
	if(c < a) c += 86400;
	u32 delta = c - a;
	result((delta >= 2 && delta <= 3) ? R_PASS : R_FAIL, "RTC ticking", "%lu s passed in 2.2 s", delta);

	//with the port set to write-only, reads give the ROM's own bytes (zero here)
	*GPIO_CTRL = 0;
	u16 v = *GPIO_DATA;
	result(v == 0 ? R_PASS : R_INFO, "GPIO read-only off", "port reads %04X when disabled", v);
}
