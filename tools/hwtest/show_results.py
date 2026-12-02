"""Prints the results dumped by run_mgba.ps1 and saves the screen as a PNG."""
import struct
import sys
from pathlib import Path

base = Path(sys.argv[1])
names = ["PASS", "FAIL", "WARN", "INFO", "SKIP"]
try:
    n = struct.unpack("<I", (base.parent / (base.name + ".count")).read_bytes()[:4])[0]
    raw = (base.parent / (base.name + ".res")).read_bytes()
except FileNotFoundError:
    print(f"{base.name}: no results (did the ROM reach tests_done?)")
    sys.exit(0)
print(f"== {base.name}: {n} results")
for i in range(n):
    r = raw[i * 96:(i + 1) * 96]
    name = r[1:24].split(b"\0")[0].decode("latin-1")
    detail = r[24:96].split(b"\0")[0].decode("latin-1")
    print(f"  {names[r[0]] if r[0] < 5 else r[0]:4}  {name:22} {detail}")

vram = base.parent / (base.name + ".vram")
if vram.exists():
    from PIL import Image
    data = vram.read_bytes()
    img = Image.new("RGB", (240, 160))
    px = img.load()
    for i in range(240 * 160):
        c = data[2 * i] | (data[2 * i + 1] << 8)
        r, g, b = c & 31, (c >> 5) & 31, (c >> 10) & 31
        px[i % 240, i // 240] = (r << 3 | r >> 2, g << 3 | g >> 2, b << 3 | b >> 2)
    img.resize((480, 320), Image.NEAREST).save(base.parent / (base.name + ".png"))
