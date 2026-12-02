"""Write test_cover.h: a synthetic 88x96 cover (gradient + shapes, no real art) in .cov layout.
With a second argument, embed that .cov file instead."""
import sys
W, H = 88, 96
def rgb(r, g, b): return (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10)
px = []
for y in range(H):
    for x in range(W):
        r, g, b = 30 + y, 40 + y // 2, 120 + y
        if (x - 44) ** 2 + (y - 46) ** 2 < 26 ** 2: r, g, b = 240, 170 - y, 60
        if 8 <= y <= 20: r, g, b = 20, 20, 40
        if 12 <= y <= 16 and 10 <= x <= 77: r, g, b = 230, 230, 230
        if y >= 84: r, g, b = 200, 30, 40
        px.append(rgb(min(r, 255), max(min(g, 255), 0), min(b, 255)))
if len(sys.argv) > 2:
    data = open(sys.argv[2], "rb").read()
else:
  data = b"COV1" + W.to_bytes(2, "little") + H.to_bytes(2, "little") + bytes(8)
  data += b"".join(p.to_bytes(2, "little") for p in px)
with open(sys.argv[1] if len(sys.argv) > 1 else "test_cover.h", "w") as f:
    f.write("static const unsigned char test_cover[%d] __attribute__((aligned(4))) = {\n" % len(data))
    for i in range(0, len(data), 24):
        f.write(",".join(str(b) for b in data[i:i+24]) + ",\n")
    f.write("};\n")
