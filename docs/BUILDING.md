# Building from source

## What you need

- [devkitPro](https://devkitpro.org/wiki/Getting_Started) with devkitARM and libgba (the `gba-dev` group). Recent versions work; the stock kernel was made with devkitARM r53.
- Python 3, for packing the kernel and the theme. The cover tool also needs Pillow (`pip install pillow`); the QR tool needs `qrcode` (`pip install qrcode`).
- Windows with PowerShell for the scripts below. On Linux or macOS, run `make` yourself and then the two Python steps at the end of `build.ps1`.

`build.ps1` expects devkitPro in `C:\devkitPro`.

## Build

```
.\build.ps1
```

This compiles the kernel, restyles the stock screens in `image.bin` and packs both into `out\ezkernelnew.bin`, ready to copy to the SD card.

```
.\build.ps1 clean
```

removes the build files.

### What the steps do

1. `make` compiles `source/` into `omega-de-kernel-main.gba`.
2. `tools/theme/make_theme.py` writes `build/image_theme.bin`: a copy of `image.bin` with the stock screens recolored to match. `image.bin` itself is never changed.
3. `tools/pack_kernel.py` puts the kernel and the image together the way the official update file is laid out: the kernel padded to 1 MB, then the image. It also checks that the kernel's data in EWRAM stays below the area plugins use, and stops the build if it doesn't.

## Other tools

| Tool | What it's for |
|---|---|
| `tools/covers/make_covers.py` | Covers and game info for the SD card (see the [manual](MANUAL.md#covers-and-game-info)) |
| `tools/qr/make_qr.py` | Remakes `source/qr_repo.h`, the QR code on the help screen. Pass a URL to point it elsewhere |
| `tools/ui_preview/build_preview.ps1` | Builds a small ROM that draws the new screens with test data and screenshots them in mGBA (`out\preview\scene*.png`). Needs mGBA in `C:\Program Files\mGBA` |
| `tools/hwtest/` | A hardware test ROM for the cart; see its [README](../tools/hwtest/README.md) |

## Version number

The version shown on the help screen is `ARTBOOK_VERSION` in `source/ez_define.h`.
