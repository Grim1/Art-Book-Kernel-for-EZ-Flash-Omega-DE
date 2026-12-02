#!/usr/bin/env python3
"""Restyle the stock screens to match the Art Book browser.

Reads the original image.bin and writes a copy (default build/image_theme.bin) in
which the screen backgrounds, the launch-menu box, the "no picture" image and the
UI color table are redrawn in the new palette. Everything is written at the same
offsets and sizes, so the kernel code and the FPGA data in image.bin are unchanged.

Usage: python make_theme.py [image.bin] [out.bin] [preview_dir]
"""
import struct
import sys
from pathlib import Path

BASE = 0x08100000
W, H = 240, 160

# image.bin addresses (ez_define.h)
SCREENS = {  # name: (address, active tab, title, rows that start a new setting)
    "SD": (0x08117890, 0, "SD CARD", ()),
    "NOR": (0x0812A490, 1, "NOR FLASH", ()),
    "SET": (0x0813D090, 2, "SETTINGS", (1, 3, 4, 5, 6, 7)),
    "SET2": (0x0814FC90, 3, "SETTINGS", (1, 2, 3, 4, 5)),
    "HELP": (0x08162890, 4, "HELP", ()),
    "RECENTLY": (0x08175490, None, "", ()),
}
# settings rows: text at y = ROW_Y0 + ROW_H * n (setwindow.c y_offset / line_x)
ROW_Y0, ROW_H = 24, 17
NOTFOUND = (0x08188090, 120, 80)
MENU = (0x0818D610, 128, 110)
COLORS = 0x08194410

# Palette (5-bit channels, same as ui_browser.c)
C_BG = (3, 3, 5)
C_PANEL = (5, 5, 8)
C_HEADER = (1, 1, 2)
C_LINE = (9, 9, 13)
C_ACCENT = (31, 19, 6)
C_DIM = (14, 14, 17)
C_SEL_BG = (9, 10, 16)

# Color table entries: offset from COLORS -> new value. Entries not listed keep
# their stock value (0x08/0x0A are not colors).
COLOR_TABLE = {
    0x00: (31, 31, 31),   # gl_color_text
    0x02: C_SEL_BG,       # gl_color_selectBG_sd
    0x04: C_SEL_BG,       # gl_color_selectBG_nor
    0x06: (0, 0, 0),      # gl_color_cheat_black (loading screens)
    0x0C: (12, 12, 16),   # gl_color_MENU_btn (buttons, disabled entries)
    0x0E: C_ACCENT,       # gl_color_selected (selected entry text)
    0x10: (6, 28, 10),    # gl_color_cheat_count
    0x12: (31, 8, 6),     # gl_color_NORFULL
    0x14: (20, 11, 2),    # gl_color_btn_clean (selected button, edit cursor)
}

TAB_W, TAB_Y, TAB_H = 20, 1, 17
HEADER_H = 19   # stock tab bar height, including its bottom line


def c555(c):
    return c[0] | (c[1] << 5) | (c[2] << 10)


def rgb(v):
    return (v & 31, (v >> 5) & 31, (v >> 10) & 31)


class Canvas:
    def __init__(self, w, h, fill):
        self.w, self.h = w, h
        self.px = [c555(fill)] * (w * h)

    def fill(self, x, y, w, h, c):
        v = c555(c) if isinstance(c, tuple) else c
        for yy in range(max(0, y), min(self.h, y + h)):
            for xx in range(max(0, x), min(self.w, x + w)):
                self.px[yy * self.w + xx] = v

    def bytes(self):
        return struct.pack(f"<{len(self.px)}H", *self.px)


def read_image(img, addr, w, h):
    o = addr - BASE
    return list(struct.unpack(f"<{w * h}H", img[o:o + w * h * 2]))


def load_font():
    """ASCII glyphs from source/asc126.h: 12 rows of 8 pixels per character."""
    root = Path(__file__).resolve().parent.parent.parent
    text = (root / "source" / "asc126.h").read_bytes().decode("latin-1")
    body = text[text.index("{") + 1:text.index("}")]
    return [int(v, 16) for v in body.split(",") if v.strip()]


FONT = None


def draw_text(cv, x, y, text, c):
    global FONT
    if FONT is None:
        FONT = load_font()
    v = c555(c)
    for ch in text:
        for row in range(12):
            bits = FONT[ord(ch) * 12 + row]
            for b in range(8):
                if bits & (0x80 >> b) and 0 <= x + b < cv.w and 0 <= y + row < cv.h:
                    cv.px[(y + row) * cv.w + x + b] = v
        x += 6


def tab_icon(img, tab):
    """The bright version of a tab icon, from the screen where that tab is active,
    with its old square background made transparent (None)."""
    addr = next(v[0] for v in SCREENS.values() if v[1] == tab)
    px = read_image(img, addr, W, H)
    x0 = tab * TAB_W + 1
    cells = [[px[(TAB_Y + y) * W + x0 + x] for x in range(TAB_W - 2)] for y in range(TAB_H)]
    # background = the most common color along the cell border
    border = [v for row in (cells[0], cells[-1]) for v in row] + [r[0] for r in cells] + [r[-1] for r in cells]
    bg = max(set(border), key=border.count)
    br = rgb(bg)

    def is_bg(v):
        return sum(abs(a - b) for a, b in zip(rgb(v), br)) <= 3
    return [[None if is_bg(v) else v for v in row] for row in cells]


def dim(v, f=0.45):
    r, g, b = rgb(v)
    return c555((int(r * f), int(g * f), int(b * f)))


def screen(img, active, title, rows):
    cv = Canvas(W, H, C_BG)
    cv.fill(0, 0, W, HEADER_H - 1, C_HEADER)
    cv.fill(0, HEADER_H - 1, W, 1, C_LINE)
    for n in rows:
        cv.fill(0, ROW_Y0 + ROW_H * n - 3, W, 1, C_LINE)
    if title:
        cv.fill(106, 5, 2, 7, C_ACCENT)
        draw_text(cv, 112, 3, title, (27, 27, 28))
    if active is None:
        return cv
    for tab in range(5):
        x0 = tab * TAB_W + 1
        if tab == active:
            cv.fill(x0 - 1, 0, TAB_W, HEADER_H - 1, C_SEL_BG)
            cv.fill(x0 - 1, HEADER_H - 3, TAB_W, 2, C_ACCENT)
        else:
            cv.fill(x0, 1, TAB_W - 2, HEADER_H - 3, C_PANEL)
        icon = tab_icon(img, tab)
        for y, row in enumerate(icon):
            for x, v in enumerate(row):
                if v is None:
                    continue
                if sum(rgb(v)) < 9:          # near-black parts would vanish on the dark bar
                    v = c555((20, 20, 24))
                cv.px[(TAB_Y + y) * W + x0 + x] = v if tab == active else dim(v, 0.55)
    return cv


def menu_box():
    _, w, h = MENU
    cv = Canvas(w, h, C_PANEL)
    cv.fill(0, 0, w, 1, C_LINE)
    cv.fill(0, h - 1, w, 1, C_LINE)
    cv.fill(0, 0, 1, h, C_LINE)
    cv.fill(w - 1, 0, 1, h, C_LINE)
    cv.fill(1, 1, w - 2, 2, C_ACCENT)
    return cv


def notfound():
    _, w, h = NOTFOUND
    cv = Canvas(w, h, C_PANEL)
    cv.fill(0, 0, w, 1, C_LINE)
    cv.fill(0, h - 1, w, 1, C_LINE)
    cv.fill(0, 0, 1, h, C_LINE)
    cv.fill(w - 1, 0, 1, h, C_LINE)
    # a simple cartridge outline in the middle
    cx, cy = w // 2 - 12, h // 2 - 14
    cv.fill(cx, cy, 24, 28, C_LINE)
    cv.fill(cx + 2, cy + 2, 20, 24, C_PANEL)
    cv.fill(cx + 5, cy + 6, 14, 10, C_DIM)
    return cv


def put(img, addr, data):
    o = addr - BASE
    assert len(img) >= o + len(data)
    img[o:o + len(data)] = data


def save_png(path, cv):
    from PIL import Image
    im = Image.new("RGB", (cv.w, cv.h))
    im.putdata([tuple(c << 3 for c in rgb(v)) for v in cv.px])
    im.resize((cv.w * 2, cv.h * 2), Image.NEAREST).save(path)


def main():
    root = Path(__file__).resolve().parent.parent.parent
    src = Path(sys.argv[1]) if len(sys.argv) > 1 else root / "image.bin"
    out = Path(sys.argv[2]) if len(sys.argv) > 2 else root / "build" / "image_theme.bin"
    preview = Path(sys.argv[3]) if len(sys.argv) > 3 else None

    orig = src.read_bytes()
    img = bytearray(orig)
    canvases = {name: screen(orig, tab, title, rows) for name, (addr, tab, title, rows) in SCREENS.items()}
    for name, (addr, *_) in SCREENS.items():
        put(img, addr, canvases[name].bytes())
    canvases["MENU"] = menu_box()
    put(img, MENU[0], canvases["MENU"].bytes())
    canvases["NOTFOUND"] = notfound()
    put(img, NOTFOUND[0], canvases["NOTFOUND"].bytes())
    for off, c in COLOR_TABLE.items():
        put(img, COLORS + off, struct.pack("<H", c555(c)))

    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(bytes(img))
    if preview:
        preview.mkdir(parents=True, exist_ok=True)
        for name, cv in canvases.items():
            save_png(preview / f"theme_{name}.png", cv)
    print(f"Wrote {out}")


if __name__ == "__main__":
    main()
