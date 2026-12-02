#!/usr/bin/env python3
"""Makes the hwtest_*.gba files from the compiled hwtest.bin.

Each file gets:
  - a game code from the kernel's save table (source/saveMODE.h), so the Omega
    kernel picks the right save type on AUTO,
  - the matching save ID string for emulators,
  - a 3 MB pseudo-random pattern at 1 MB that the ROM tests read back.

Usage: python build.py hwtest.bin out_dir
"""
import struct
import sys
from pathlib import Path

PATTERN_OFF = 0x100000
PATTERN_LEN = 0x300000
MARKER = b"HWTEST_VARIANT!\0"

# name, save kind (hwtest.h), save ID, game code (from saveMODE.h), kernel save mode
VARIANTS = [
    ("hwtest_nosave", 0, b"", "HWTS", "none (unknown code: kernel gives 64K)"),
    ("hwtest_sram", 1, b"SRAM_V113", "AFZJ", "0x11 SRAM"),
    ("hwtest_eeprom512", 2, b"EEPROM_V124", "AMAJ", "0x21 EEPROM 512B"),
    ("hwtest_eeprom8k", 3, b"EEPROM_V124", "AMZE", "0x22 EEPROM 8K"),
    ("hwtest_flash64", 4, b"FLASH512_V131", "A2NJ", "0x33 Flash 64K"),
    ("hwtest_flash128", 5, b"FLASH1M_V103", "AXVJ", "0x31 Flash 128K"),
]


def pattern_word(off):
    h = (off * 0x9E3779B1) & 0xFFFFFFFF
    h ^= h >> 15
    h = (h * 0x85EBCA77) & 0xFFFFFFFF
    h ^= h >> 13
    return h


def pattern():
    import array
    words = array.array("I", (pattern_word(o) for o in range(PATTERN_OFF, PATTERN_OFF + PATTERN_LEN, 4)))
    if sys.byteorder != "little":
        words.byteswap()
    return words.tobytes()


def check_table(code, mode):
    table = (Path(__file__).resolve().parent.parent.parent / "source" / "saveMODE.h").read_text(errors="replace")
    if code == "HWTS":
        assert '"HWTS"' not in table
        return
    want = mode.split()[0]
    assert f'{{"{code}",{want}}}' in table, (code, want)


def main():
    binfile = Path(sys.argv[1])
    out = Path(sys.argv[2])
    out.mkdir(parents=True, exist_ok=True)
    code = bytearray(binfile.read_bytes())
    assert len(code) <= PATTERN_OFF, f"code is {len(code)} bytes, over {PATTERN_OFF}"
    m = code.find(MARKER)
    assert m >= 0 and code.find(MARKER, m + 1) < 0, "variant marker missing or not unique"
    # the GPIO registers (RTC) sit at 0xC4-0xC9 and must be zero in the ROM
    assert code[0xC4:0xCA] == bytes(6), f"ROM bytes at C4..C9 are {code[0xC4:0xCA].hex()}"
    pat = pattern()
    for name, kind, save_id, gamecode, mode in VARIANTS:
        check_table(gamecode, mode)
        rom = bytearray(code)
        rom[m:m + 16] = save_id.ljust(16, b"\0")
        rom[m + 16:m + 32] = struct.pack("<4I", kind, PATTERN_OFF, PATTERN_LEN, PATTERN_OFF + PATTERN_LEN)
        # header: title, game code, maker, fixed byte, complement
        rom[0xA0:0xAC] = b"HWTEST".ljust(12, b"\0")
        rom[0xAC:0xB0] = gamecode.encode()
        rom[0xB0:0xB2] = b"00"
        rom[0xB2] = 0x96
        chk = 0
        for b in rom[0xA0:0xBD]:
            chk -= b
        rom[0xBD] = (chk - 0x19) & 0xFF
        rom = rom.ljust(PATTERN_OFF, b"\xff") + pat
        (out / f"{name}.gba").write_bytes(rom)
        print(f"{name}.gba  code {gamecode}  kernel save mode {mode}")


if __name__ == "__main__":
    main()
