# GBA hardware test ROM

Checks the console and the cartridge and lists PASS / FAIL / WARN / INFO for each test.
Use it to see whether the Omega (and this kernel) behaves like a real cart.

## Build

    powershell -File tools\hwtest\build.ps1

This makes `out\hwtest\hwtest_*.gba`, one file per save type. Each file uses a game code
the kernel's save table knows, so the kernel picks the right save type with SAVE TYPE on AUTO.

| File                  | Code | Save            |
|-----------------------|------|-----------------|
| hwtest_nosave.gba     | HWTS | none            |
| hwtest_sram.gba       | AFZJ | SRAM 32K        |
| hwtest_eeprom512.gba  | AMAJ | EEPROM 512B     |
| hwtest_eeprom8k.gba   | AMZE | EEPROM 8K       |
| hwtest_flash64.gba    | A2NJ | Flash 64K       |
| hwtest_flash128.gba   | AXVJ | Flash 128K      |

Every file is 4 MB. The last 3 MB hold a known pattern, which the ROM tests read back.

## On the cart

1. Copy the files to the SD card.
2. In Settings, turn on Game clock (RTC) to test the clock.
3. Launch a file. The tests take about 10-20 seconds, then the list shows.
   Up/Down browse, L/R page, START runs everything again.
4. Turn the GBA off, wait a little, and run the same file again.
   "Save kept: data from run 1 survived" shows the save made it to the SD card.

## What it tests

- System: BIOS checksum, IWRAM/EWRAM/VRAM/palette/OAM, timers, IRQs, DMA.
- ROM: reads the pattern at each wait-state setting (words, halves, bytes, random, DMA),
  speed, WS1/WS2 mirrors, open bus past the end.
- Save: SRAM size/mirror/bus width; Flash ID, erase, write, banks, sector erase;
  EEPROM all blocks and address width; a record kept across runs.
- RTC: date/time, status, time-only read, ticking, GPIO read-back off.

## In mGBA

    powershell -File tools\hwtest\run_mgba.ps1 [-Only hwtest_sram,hwtest_flash128] [-Runs 2]

Runs each file in mGBA with gdb, stops when the tests finish and prints the results.
Expected: "Flash rewrite" INFO (mGBA and the Omega let a write set bits back to 1),
and in mGBA an RTC WARN on every file except hwtest_flash128 (mGBA turns its clock on by game code only).

## Omega baseline (stock K1.06, 2026-12-02)

No FAILs. Expected on the Omega: flash erase WARNs (erase is acknowledged but the data
stays; writes overwrite), "Flash rewrite" INFO, EEPROM writes of about 7 us, "Past ROM end" leftover data.
A FAIL that isn't listed here after a kernel change is a regression.

## Planned (later)

1. Exact ROM timing: cycle counts per wait-state setting, 128K-boundary reads, prefetch,
   DMA from ROM, compared to real hardware.
2. A 32 MB variant: upper address range, EEPROM for ROMs over 16 MB (mode 0x23), NOR vs PSRAM.
3. A guided screen for kernel features: in-game menu hotkeys, real-time save, cheats, sleep,
   reset to menu, play time.
4. Rumble, tilt, gyro and solar sensors; open test suites run from the cart; a list of fussy games.
