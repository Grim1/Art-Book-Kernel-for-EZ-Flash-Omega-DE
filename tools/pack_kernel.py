#!/usr/bin/env python3
"""Pack the compiled kernel and image.bin into a flashable ezkernelnew.bin.

Layout (matches the official ezkernelnew.bin):
  0x000000  kernel .gba, zero-padded to exactly 1 MiB
  0x100000  image.bin (UI graphics, colors and FPGA firmware), unchanged

The header title, game code and maker are set the way the official kernel
has them, and the header checksum is recomputed.
"""
import re
import sys
from pathlib import Path

KERNEL_SLOT = 0x100000  # image.bin is mapped at 0x08100000
EWRAM_LIMIT = 0x0203FBF8  # POGO_ARGS_ADDR


def main() -> int:
    root = Path(__file__).resolve().parent.parent
    gba = Path(sys.argv[1]) if len(sys.argv) > 1 else root / "omega-de-kernel-main.gba"
    image = Path(sys.argv[2]) if len(sys.argv) > 2 else root / "image.bin"
    out = Path(sys.argv[3]) if len(sys.argv) > 3 else root / "out" / "ezkernelnew.bin"

    # EWRAM data must end below the plugin arguments at 0x0203FBF8 (and the
    # 256 KB end of EWRAM, past which addresses wrap onto the start of it).
    mapfile = root / "build" / (gba.stem + ".map")
    if mapfile.exists():
        m = re.search(r"(0x[0-9a-fA-F]+)\s+__sbss_end__", mapfile.read_text(errors="replace"))
        if m and int(m.group(1), 16) > EWRAM_LIMIT:
            print(f"ERROR: EWRAM data ends at {m.group(1)}, past {EWRAM_LIMIT:#x}.")
            return 1

    code = bytearray(gba.read_bytes())
    if len(code) > KERNEL_SLOT:
        print(f"ERROR: kernel is {len(code):#x} bytes, more than the {KERNEL_SLOT:#x} slot.")
        return 1

    code[0xA0:0xB0] = bytes(16)   # title + game code: blank, like the official kernel
    code[0xB0:0xB2] = b"01"       # maker code
    chk = 0
    for b in code[0xA0:0xBD]:
        chk = (chk - b) & 0xFF
    code[0xBD] = (chk - 0x19) & 0xFF

    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(bytes(code) + bytes(KERNEL_SLOT - len(code)) + image.read_bytes())
    free = KERNEL_SLOT - len(code)
    print(f"Wrote {out} ({out.stat().st_size} bytes). Kernel {len(code)} bytes, {free} bytes ({free // 1024} KB) free.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
