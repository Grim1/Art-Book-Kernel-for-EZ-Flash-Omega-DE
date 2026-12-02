"""Convert raw mode-3 VRAM dumps (240x160 BGR555) to 2x PNGs."""
import sys
from pathlib import Path
from PIL import Image
for p in sys.argv[1:]:
    raw = Path(p).read_bytes()[:240 * 160 * 2]
    img = Image.new("RGB", (240, 160))
    px = img.load()
    for i in range(240 * 160):
        c = raw[2 * i] | (raw[2 * i + 1] << 8)
        r, g, b = c & 31, (c >> 5) & 31, (c >> 10) & 31
        px[i % 240, i // 240] = (r << 3 | r >> 2, g << 3 | g >> 2, b << 3 | b >> 2)
    img.resize((480, 320), Image.NEAREST).save(Path(p).with_suffix(".png"))
