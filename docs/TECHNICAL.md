# Technical notes

How the Art Book kernel works inside, for people who want to build on it or debug it. For using the kernel, see the [manual](MANUAL.md).

## Base

The kernel is the official EZ-Flash Omega DE kernel K1.06 (Apache 2.0) with a new user interface and extra features. The boot, loading, save, patching (add-ons), NOR and firmware-update code is the stock code, with small fixes. The new code is mostly in:

| File | What's in it |
|---|---|
| `source/ui_browser.c` | Game list, covers, details page, Start menu, favorites, play time, stats, random game, launch memory, dialogs |
| `source/ui_library.c` | The library index used by Genre & year and Random game |
| `source/ui_settings.c` | Settings and help screens (replaces the stock `setwindow*.c` and `helpwindow.c`) |
| `source/ui_dialog.c` | Pop-ups, progress bars and the loading screen |
| `source/ezkernelnew.c` | The stock main loop, with the new hooks: resume, save protection, save backups, plugins, hidden folders, boot intro |
| `source/showcht.c` | Stock cheat code, restyled, plus saving and loading the chosen cheats |

## SD card layout

```
/SYSTEM/
    SAVER/          saves (<game>.sav), save types (<game>.mde), chosen cheats (<game>.chs)
    RTS/            save states
    PATCH/          add-on patch cache (.pat)
    CHEAT/          cheat files (.cht)
    IMGS/           stock thumbnails (not used by the new browser)
    PLUG/           plugins: <extension>.gba or <extension>.bin
    COVERS/         <GAMECODE>.cov, box art (made by the cover tool)
    META/           <GAMECODE>.txt, game info (made by the cover tool)
    RECENT.TXT      recently played
    FAVORITES.TXT   favorites, one path per line
    GAMEDATA.BIN    ratings, play time, launches, last played, remembered launch line
    LIBRARY.BIN     library index for Genre & year and Random game
    SESSION.BIN     the game being played, for counting play time
/BACKUP/
    SAVER/          <save>.1 (newest) to <save>.5 (oldest)
```

The stock kernel uses `/SAVER`, `/RTS`, `/PATCH`, `/CHEAT` and `/IMGS` at the root; this kernel expects them inside `/SYSTEM`, like SimpleDE.

## File formats

### Covers: `/SYSTEM/COVERS/<GAMECODE>.cov`

A 16-byte header: `"COV1"`, width (u16), height (u16), 8 reserved bytes. Then width × height pixels in GBA 15-bit color (u16, little endian), row by row. Made by `tools/covers/make_covers.py`.

### Game info: `/SYSTEM/META/<GAMECODE>.txt`

Plain `key=value` lines: `title`, `year`, `genre`, `dev`, `pub`, and the optional `desc` you write yourself. The cover tool keeps an existing `desc=` line when it rewrites the file. The data comes from the [libretro database](https://github.com/libretro/libretro-database) (No-Intro names and metadat), matched by the game code in the ROM header at 0xAC.

### Game data: `/SYSTEM/GAMEDATA.BIN`

An array of 24-byte records:

| Offset | Size | Field |
|---|---|---|
| 0 | 8 | key: the 4-letter game code, or `#` and a hash of the file name for ROMs without one |
| 8 | 1 | rating, 0-5 |
| 9 | 1 | flags: bit 7 = launch line remembered, bits 0-1 = the line |
| 10 | 2 | launches |
| 12 | 4 | play time in seconds |
| 16 | 4 | last played (FAT date/time) |
| 20 | 4 | reserved |

Because the key is the game code, two copies of the same game (for example two revisions) share one record.

### Play time: `/SYSTEM/SESSION.BIN`

`"PLAY"`, the game key (8 bytes) and the start time (FAT date/time). It's written when a game starts. At the next kernel start (the in-game menu hotkey, or a power cycle) the time since then is added to the game's play time, and the file is cleared. Sessions over 6 hours are dropped. Needs the cart's clock to be set.

### Library: `/SYSTEM/LIBRARY.BIN`

`"LIB1"`, a u32 count, then 256-byte records: path (224), genre (24), game code (4), year (u16), padding (u16). Built by scanning the card up to 6 folders deep, skipping `/SYSTEM`, `/BACKUP` and names starting with a dot. Rebuilt when it's missing or when you press START in Genre & year.

### Chosen cheats: `/SYSTEM/SAVER/<game>.chs`

A u16 count, then that many u16 line numbers in the game's `.cht` file. Only written when Remember launch is on.

## Settings

Settings are stored in the cart's NOR flash (the stock System Setting block), as u16 values by index. The new ones:

| Index | Setting |
|---|---|
| 23 | Remember launch |
| 24 | Show system folders |
| 25 | Boot intro |

Reading a setting back from NOR straight after it was written returned the old value on real hardware, so values the kernel needs right away (like Show system folders) are also kept in RAM.

## How some features work

- **Resume:** at power-on, after the save is stored, the kernel checks whether A is held. If so, it starts the first game in the recently played list with the remembered launch line (or with add-ons if any add-on switch is on), skipping the launch menu.
- **Save protection:** when storing the save at power-on, the kernel checks whether the cart's save memory is completely blank. If it is and the SD card's save has data, it asks before overwriting.
- **Save backups:** before a game with an existing save starts, the save is copied to `/BACKUP/SAVER`, rotating 5 versions.
- **Boot intro:** the stock kernel starts games with a soft reset, or a hard reset (with the BIOS logo) when L is held. The setting swaps the two. L is read as held when A is pressed.
- **Plugins:** a file whose extension has a plugin in `/SYSTEM/PLUG` (`<ext>.gba` or `<ext>.bin`) is loaded after the plugin, and the plugin gets the file through PogoShell-style arguments. This code is adapted from SimpleDE (Kuwanger's PogoShell integration).
- **EWRAM:** the kernel's data must end below 0x0203FBF8, where plugin arguments go. `tools/pack_kernel.py` checks this. Large temporary buffers share `pReadCache` (128 KB); its layout is noted in `ui_browser.c`.

## Hardware notes

From the [hardware test ROM](../tools/hwtest/README.md), on a Rev B cart:

- The Omega acknowledges flash save erase commands but keeps the data; writes overwrite bytes instead of only clearing bits.
- EEPROM answers at 0x0D000000.
- Reading past the end of a ROM returns leftover data instead of open bus.
