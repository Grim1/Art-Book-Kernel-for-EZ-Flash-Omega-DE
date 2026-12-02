#!/usr/bin/env python3
"""Make box-art covers and game info for the Omega kernel's game browser.

Scans an SD card for .gba files, looks each one up in the libretro database
(by the game code in the ROM header), downloads the box art from
libretro-thumbnails and writes, on the card:
    /SYSTEM/COVERS/<GAMECODE>.cov   cover image
    /SYSTEM/META/<GAMECODE>.txt     title, year, genre, developer, publisher
A "desc=" line you add to a .txt file yourself is kept when it is rewritten;
the details page shows it with START.

Usage:
    python make_covers.py E:\\              add covers that are missing
    python make_covers.py E:\\ --force      redo every cover
    python make_covers.py E:\\ --dry-run    only show what would be done

Needs Pillow (pip install pillow). Downloads are cached next to this script.
"""
import argparse
import difflib
import re
import sys
import time
import unicodedata
import urllib.parse
import urllib.request
import zlib
from pathlib import Path

from PIL import Image

SYSTEM = "Nintendo - Game Boy Advance"
DAT_URL = ("https://raw.githubusercontent.com/libretro/libretro-database/master/"
           "metadat/no-intro/" + urllib.parse.quote(SYSTEM) + ".dat")
META_URL = ("https://raw.githubusercontent.com/libretro/libretro-database/master/"
            "metadat/{field}/" + urllib.parse.quote(SYSTEM) + ".dat")
META_FIELDS = {"releaseyear": "year", "genre": "genre", "developer": "dev", "publisher": "pub"}
ART_URLS = [
    "https://raw.githubusercontent.com/libretro-thumbnails/" + SYSTEM.replace(" ", "_")
    + "/master/Named_Boxarts/{name}.png",
    "https://thumbnails.libretro.com/" + urllib.parse.quote(SYSTEM) + "/Named_Boxarts/{name}.png",
]
COVER_MAX_W, COVER_MAX_H = 104, 96          # must match UI_COVER_MAX_W/H in ui_browser.h
SKIP_DIRS = {"SYSTEM", "BACKUP"}
CACHE = Path(__file__).resolve().parent / "cache"
DAT_MAX_AGE = 30 * 24 * 3600
USER_AGENT = "omega-kernel-covers/1.0"


# --- libretro database ---------------------------------------------------------------
def fetch(url):
    req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
    with urllib.request.urlopen(req, timeout=30) as r:
        return r.read()


def cached(name, url):
    path = CACHE / name
    if not path.exists() or time.time() - path.stat().st_mtime > DAT_MAX_AGE:
        print(f"Downloading {name}...")
        CACHE.mkdir(parents=True, exist_ok=True)
        path.write_bytes(fetch(url))
    return path.read_text(encoding="utf-8", errors="replace")


def load_dat():
    text = cached("gba.dat", DAT_URL)
    games = []
    for block in re.findall(r"^game \((.*?)^\)", text, re.S | re.M):
        name = re.search(r'^\s*name "(.*)"', block, re.M)
        if not name:
            continue
        serial = re.search(r'serial "(\w{4})"', block)
        crc = re.search(r"crc ([0-9A-Fa-f]{8})", block)
        size = re.search(r"size (\d+)", block)
        games.append({
            "name": name.group(1),
            "serial": serial.group(1).upper() if serial else None,
            "crc": crc.group(1).upper() if crc else None,
            "size": int(size.group(1)) if size else None,
        })
    return games


def load_meta():
    """crc -> {"year": .., "genre": .., "dev": .., "pub": ..}"""
    meta = {}
    for field, key in META_FIELDS.items():
        text = cached(f"gba_{field}.dat", META_URL.format(field=field))
        for block in re.findall(r"^game \((.*?)^\)", text, re.S | re.M):
            crc = re.search(r"crc ([0-9A-Fa-f]{8})", block)
            val = re.search(r'^\s*' + field + r' "(.*)"', block, re.M)
            if crc and val:
                meta.setdefault(crc.group(1).upper(), {})[key] = val.group(1)
    return meta


def ascii_text(s):
    """The kernel font has ASCII and GBK only: drop accents and other symbols."""
    s = unicodedata.normalize("NFKD", s).encode("ascii", "ignore").decode()
    return re.sub(r"\s+", " ", s).strip()


def display_title(name):
    """No-Intro name to a plain title: drop the (Region) tags, put ", The" back in front."""
    t = re.sub(r"\s*\(.*$", "", name).strip()
    m = re.match(r"^(.*?), (The|A|An)( - .*)?$", t)
    if m:
        t = f"{m.group(2)} {m.group(1)}{m.group(3) or ''}"
    return ascii_text(t)


def write_meta(path, entry, meta):
    lines = [f"title={display_title(entry['name'])}"]
    info = meta.get(entry["crc"] or "", {})
    for key in ("year", "genre", "dev", "pub"):
        if info.get(key):
            val = ascii_text(info[key])
            if key == "genre":      # "Role-playing (RPG)" -> "RPG"
                m = re.search(r"\(([^)]+)\)", val)
                val = m.group(1) if m else val
            lines.append(f"{key}={val}")
    if path.exists():   # keep the user's own description
        old = path.read_text(encoding="ascii", errors="ignore").splitlines()
        lines += [l for l in old if l.startswith("desc=")]
    path.parent.mkdir(parents=True, exist_ok=True)
    with open(path, "w", encoding="ascii", errors="ignore", newline="\n") as f:
        f.write("\n".join(lines) + "\n")


# --- ROMs ------------------------------------------------------------------------------
def find_roms(root):
    for p in sorted(root.rglob("*")):
        rel = p.relative_to(root).parts
        if rel and rel[0].upper() in SKIP_DIRS:
            continue
        if p.is_file() and p.suffix.lower() == ".gba" and not p.name.startswith("._"):
            yield p


def game_code(rom):
    with open(rom, "rb") as f:
        f.seek(0xAC)
        code = f.read(4).decode("ascii", "replace")
    return code if re.fullmatch(r"[A-Z0-9]{4}", code) else None


def crc32(path):
    crc = 0
    with open(path, "rb") as f:
        while chunk := f.read(1 << 20):
            crc = zlib.crc32(chunk, crc)
    return f"{crc:08X}"


def clean_title(s):
    s = re.sub(r"\.gba$", "", s, flags=re.I)
    s = re.sub(r"^\d{4}\s*-\s*", "", s)          # "0123 - Title" numbered sets
    return s.lower()


def pick_entry(rom, code, by_serial, games):
    """Returns (dat entry, how it matched) or (None, reason)."""
    if code and code in by_serial:
        cands = by_serial[code]
        if len(cands) == 1:
            return cands[0], "code"
        crc = crc32(rom)
        for g in cands:
            if g["crc"] == crc:
                return g, "code+crc"
        title = clean_title(rom.name)
        best = max(cands, key=lambda g: difflib.SequenceMatcher(None, title, g["name"].lower()).ratio())
        return best, "code+name"
    # No code match (homebrew, hacks with new codes): try the file name.
    names = {g["name"].lower(): g for g in games}
    hit = difflib.get_close_matches(clean_title(rom.name), list(names), n=1, cutoff=0.85)
    if hit:
        return names[hit[0]], "name"
    return None, "no match"


# --- art -------------------------------------------------------------------------------
def thumb_name(name):
    return re.sub(r'[&*/:`<>?\\|"]', "_", name)


def get_art(name):
    CACHE.mkdir(parents=True, exist_ok=True)
    local = CACHE / "boxart" / (thumb_name(name) + ".png")
    if local.exists():
        return local
    local.parent.mkdir(parents=True, exist_ok=True)
    for url in ART_URLS:
        try:
            data = fetch(url.format(name=urllib.parse.quote(thumb_name(name))))
        except Exception:
            continue
        if data[:8] == b"\x89PNG\r\n\x1a\n":
            local.write_bytes(data)
            return local
    return None


BAYER4 = [[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]


def to_cov(png):
    img = Image.open(png).convert("RGB")
    scale = min(COVER_MAX_W / img.width, COVER_MAX_H / img.height)
    w = max(1, min(COVER_MAX_W, round(img.width * scale)))
    h = max(1, min(COVER_MAX_H, round(img.height * scale)))
    img = img.resize((w, h), Image.LANCZOS)
    out = bytearray(b"COV1" + w.to_bytes(2, "little") + h.to_bytes(2, "little") + bytes(8))
    px = img.load()
    for y in range(h):
        for x in range(w):
            d = (BAYER4[y & 3][x & 3] - 7.5) / 2       # ordered dither, about +-4 of 255
            r, g, b = (min(31, max(0, int((c + d) * 31 / 255 + 0.5))) for c in px[x, y])
            out += (r | (g << 5) | (b << 10)).to_bytes(2, "little")
    return bytes(out)


# ---------------------------------------------------------------------------------------
def main():
    ap = argparse.ArgumentParser(description="Make covers for the Omega kernel browser.")
    ap.add_argument("sd", type=Path, help="SD card root, e.g. E:\\")
    ap.add_argument("--force", action="store_true", help="redo covers that already exist")
    ap.add_argument("--dry-run", action="store_true", help="only show what would be done")
    a = ap.parse_args()
    if not a.sd.is_dir():
        sys.exit(f"{a.sd} is not a folder")

    games = load_dat()
    by_serial = {}
    for g in games:
        if g["serial"]:
            by_serial.setdefault(g["serial"], []).append(g)

    meta = load_meta()
    cover_dir = a.sd / "SYSTEM" / "COVERS"
    meta_dir = a.sd / "SYSTEM" / "META"
    seen = set()          # each game code is handled once
    made = infos = skipped = 0
    missing = []
    for rom in find_roms(a.sd):
        code = game_code(rom)
        rel = rom.relative_to(a.sd)
        if not code:
            missing.append((rel, "no game code in the ROM header"))
            continue
        if code in seen:
            continue
        seen.add(code)
        cover = cover_dir / f"{code}.cov"
        info = meta_dir / f"{code}.txt"
        need_cover = a.force or not cover.exists()
        need_info = a.force or not info.exists()
        if not need_cover and not need_info:
            skipped += 1
            continue
        entry, how = pick_entry(rom, code, by_serial, games)
        if not entry:
            missing.append((rel, "not in the libretro database"))
            continue
        if a.dry_run:
            print(f"  {code}  {entry['name']}  ({how})")
            continue
        if need_info:
            write_meta(info, entry, meta)
            infos += 1
        if need_cover:
            art = get_art(entry["name"])
            if not art:
                missing.append((rel, f"no box art for \"{entry['name']}\""))
                continue
            cover_dir.mkdir(parents=True, exist_ok=True)
            cover.write_bytes(to_cov(art))
            made += 1
        print(f"  {code}  {entry['name']}")

    print(f"\n{made} covers and {infos} info files made, {skipped} games already done, "
          f"{len(missing)} without a cover.")
    for rel, why in missing:
        print(f"  - {rel}: {why}")


if __name__ == "__main__":
    main()
