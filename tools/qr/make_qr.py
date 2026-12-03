#!/usr/bin/env python3
"""Writes source/qr_repo.h: the QR code on the help screen (the project page).

Usage:  python tools/qr/make_qr.py [url]
Needs the qrcode package (pip install qrcode).
"""
import sys
from pathlib import Path

import qrcode

URL = "https://github.com/Grim1/Art-Book-Kernel-for-EZ-Flash-Omega-DE"
OUT = Path(__file__).resolve().parents[2] / "source" / "qr_repo.h"


def main():
    url = sys.argv[1] if len(sys.argv) > 1 else URL
    qr = qrcode.QRCode(error_correction=qrcode.constants.ERROR_CORRECT_M, border=0)
    qr.add_data(url)
    qr.make(fit=True)
    m = qr.get_matrix()
    n = len(m)
    stride = (n + 7) // 8
    lines = [
        "//Made by tools/qr/make_qr.py - do not edit.",
        f"//{url}",
        f"#define QR_SIZE   {n}",
        f"#define QR_STRIDE {stride}",
        "static const unsigned char qr_bits[QR_SIZE * QR_STRIDE] = {",
    ]
    for row in m:
        b = bytearray(stride)
        for x, dark in enumerate(row):
            if dark:
                b[x // 8] |= 0x80 >> (x % 8)
        lines.append("\t" + ", ".join(f"0x{v:02X}" for v in b) + ",")
    lines.append("};")
    OUT.write_text("\n".join(lines) + "\n", encoding="ascii")
    print(f"{OUT}: {n}x{n} modules, version {qr.version}")


if __name__ == "__main__":
    main()
