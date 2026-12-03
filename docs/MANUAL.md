# Art Book Kernel manual

Version 1.0, for the EZ-Flash Omega Definitive Edition.
This is an unofficial kernel; it has only been tested on a Rev B cart.

- [Installing](#installing)
- [The game list](#the-game-list)
- [Starting a game](#starting-a-game)
- [Game details](#game-details)
- [The Start menu](#the-start-menu)
- [Settings](#settings)
- [Help screen](#help-screen)
- [Covers and game info](#covers-and-game-info)
- [Saves and backups](#saves-and-backups)
- [Cheats](#cheats)
- [Questions and problems](#questions-and-problems)

---

## Installing

1. Download `ezkernelnew.bin` from the latest release.
2. **If you used the official kernel before:** the Art Book kernel keeps its own files in a `SYSTEM` folder. Make a `SYSTEM` folder on the SD card and move these folders into it, if you have them: `SAVER`, `RTS`, `PATCH`, `CHEAT`, `IMGS`.

   | Before | After |
   |---|---|
   | `/SAVER` | `/SYSTEM/SAVER` |
   | `/RTS` | `/SYSTEM/RTS` |
   | `/PATCH` | `/SYSTEM/PATCH` |
   | `/CHEAT` | `/SYSTEM/CHEAT` |
   | `/IMGS` | `/SYSTEM/IMGS` |

   If you skip this, your games still work, but the kernel won't find your old saves.
   **If you used SimpleDE:** your folders are already in the right place.
3. Copy `ezkernelnew.bin` to the root of the SD card.
4. Put the SD card in the cart and switch the console on. The cart installs the kernel and starts it.

The first start can take a moment while the kernel makes its folders.

**Firmware updates** (the cart's own chip, not the kernel) still work: if your cart's firmware is older than the one built into the kernel, it offers to update it at power-on.

## The game list

The list of games and folders is on the left. The selected game's cover is on the right, with its name underneath. A game without a cover gets a generated card.

| Button | What it does |
|---|---|
| **Up / Down** | Move through the list |
| **A** | Start the game, or open the folder |
| **B** | Go back to the folder above |
| **L / R** | Jump to the previous / next letter |
| **SELECT** | Add the game to favorites, or take it off (favorites have a star) |
| **RIGHT** | Game details |
| **START** | The Start menu |
| **L + A** | Multiboot: send the game to a second console over a link cable |

The kernel's own folders (`SYSTEM`, `BACKUP`) and hidden files (names starting with a dot, such as the `._` files a Mac leaves behind) are not shown. You can show them again in [Settings](#settings).

### Resume

Hold **A** while you switch the console on, and keep holding it until the game starts. The cart goes straight into the last game you played, without stopping at the list.

## Starting a game

Pressing **A** on a game opens the launch menu:

| Line | What it does |
|---|---|
| **Clean boot** | Starts the game as it is, with nothing added |
| **Boot with add-on** | Starts the game with the add-ons turned on in Settings: soft reset, save states, sleep and cheats |
| **Write to NOR clean** | Copies the game to the cart's NOR flash memory, so it starts without the SD card |
| **Write to NOR add-on** | The same, with the add-ons |
| **Save type** | Left / Right to choose the save type. Leave it on AUTO unless a game doesn't save |
| **Cheat** | Choose cheats (only shown if the game has a cheat file and cheats are on in Settings) |

**Boot intro:** hold **L** while you press **A** to do the opposite of the Boot intro setting: show the Game Boy logo animation, or skip it.

## Game details

Press **RIGHT** on a game. You'll see:

- the cover, title, year and genre
- the developer
- your star rating
- total play time and when you last played it
- whether the game has a save

| Button | What it does |
|---|---|
| **Up / Down** | Previous / next game |
| **L / R** | Rate the game, 0 to 5 stars |
| **SELECT** | Add to or remove from favorites |
| **START** | Show the game's description, if it has one |
| **A** | Start the game |
| **B** or **LEFT** | Back to the list |

The cover, title, year, genre and developer come from the [cover tool](#covers-and-game-info). Ratings, play time and the rest are kept by the cart itself.

**Descriptions:** to add one, open the game's file in `/SYSTEM/META` (named after its 4-letter game code, such as `AGSE.txt`) and add a line that starts with `desc=`, for example:

```
desc=A young adept sets out to stop the alchemy that could end the world.
```

## The Start menu

Press **START** in the game list.

| Item | What it does |
|---|---|
| **Genre & year** | Your whole SD card grouped by genre or by year. **SELECT** switches between the two, **START** scans the card again (after you add games) |
| **Favorites** | Games you marked with **SELECT** |
| **Recently played** | The last games you played |
| **Random game** | Shows a random game. **R**, **RIGHT** or **SELECT** picks another, **A** starts it |
| **Play stats** | Total play time, how many games you've played, how many times you've started a game, and your 5 most played games |
| **NOR flash games** | Games you've written to the cart's NOR flash |
| **Settings** | See below |
| **Delete file** | Deletes the selected file from the SD card (it asks first) |

The first time you open **Genre & year** or **Random game**, the cart scans the SD card for games. This takes a moment. Games without game info end up under **Unknown**.

**Play time** is counted when you come back to the kernel: through the in-game menu hotkey, or by switching off and on again. The cart's clock must be set (see Settings, Date & time). Sessions longer than 6 hours are not counted, because the cart was probably just left on.

## Settings

Choose **Settings** in the Start menu. Use **Up / Down** to move and **A** (or **Left / Right**) to change a setting. **B** saves and goes back; **R** opens the help screen.

### General

| Setting | What it does |
|---|---|
| **Date & time** | Sets the cart's clock. Press **A**, use **Left / Right** to pick a field and **Up / Down** to change it, then **A** to save |
| **Language** | English or Chinese |
| **Show system folders** | Shows the `SYSTEM` and `BACKUP` folders and hidden files in the game list |

### Starting games

| Setting | What it does |
|---|---|
| **Boot intro** | Games start with the Game Boy logo animation. Holding **L** when you start a game does the opposite |
| **Remember launch** | Each game remembers how you started it last time (clean or with add-ons) and which cheats you chose. The launch menu opens on that line |
| **Backup save at boot** | When on, the save is stored to the SD card at power-on without asking |
| **Game clock (RTC)** | Gives games that use a clock (such as some Pokémon games) the real time |
| **Fast patch engine** | A faster way of adding the add-ons. Turn it off if a game misbehaves with add-ons |

### In-game add-ons

These only apply when you choose **Boot with add-on**.

| Setting | What it does |
|---|---|
| **Soft reset** | A button combination restarts the game |
| **Save state** | Save and load the whole game at any moment |
| **Sleep** | Puts the console to sleep to save battery |
| **Cheats** | Lets you choose cheats in the launch menu |
| **Sleep hotkey** | The buttons for sleep (or for saving a state, if only save states are on) |
| **Menu hotkey** | The buttons for the in-game menu (or for loading a state) |

### Cart

| Setting | What it does |
|---|---|
| **Mode B** | What the cart does in mode B: rumble, extra RAM or link |
| **LED** | Turns the cart's light on or off |
| **Breathing light** | The color of the light while idle |
| **SD activity light** | The color of the light when the SD card is busy |

## Help screen

Press **R** in Settings. It lists the main buttons and shows a QR code that links to the project page. It also shows the kernel version (Art Book 1.0) and your cart's firmware version and revision.

## Covers and game info

The cover tool runs on your computer. It finds every `.gba` game on the SD card, looks it up in the free [libretro](https://www.libretro.com/) game database and saves:

- the box art in `/SYSTEM/COVERS`
- the title, year, genre, developer and publisher in `/SYSTEM/META`

**What you need:** [Python 3](https://www.python.org/downloads/) and Pillow. After installing Python, open a command prompt and run:

```
pip install pillow
```

**Running it:** the tool is `make_covers.py` in the `tools/covers` folder. Plug the SD card into your computer, open a command prompt in that folder and run the tool with the card's drive letter:

```
python make_covers.py E:\
```

| Option | What it does |
|---|---|
| *(nothing)* | Adds covers and info for games that don't have them yet |
| `--force` | Redoes every game |
| `--dry-run` | Only shows what it would do |

Run it again whenever you add games. Then, in **Genre & year**, press **START** to scan the card again.

Games are found by the 4-letter code inside the game file, so it works even if you renamed your games. Hacks and homebrew usually aren't in the database and get a generated card instead.

## Saves and backups

Saves work like the official kernel: while you play, the game saves to the cart's memory. The next time you switch the console on, the kernel stores that save on the SD card in `/SYSTEM/SAVER`, named after the game.

**Always switch the console off and on again (or use the in-game menu) after playing**, so the save gets stored on the SD card before you start another game.

**Backups:** every time you start a game that has a save, the kernel first keeps a copy in `/BACKUP/SAVER`. The 5 most recent copies are kept: `.1` is the newest, `.5` the oldest. To restore one, copy it to `/SYSTEM/SAVER` and rename it to the game's save name (for example `Golden Sun.sav.2` becomes `Golden Sun.sav`).

**Save protection:** if a game's save on the cart is completely empty but the SD card has a save for it, the kernel asks before storing:

- **A (Keep)** keeps the SD card's save. Choose this unless you deleted your save on purpose.
- **B (Overwrite)** stores the empty save.

## Cheats

1. Put cheat files (`.cht`) in `/SYSTEM/CHEAT`. They're the same files the official kernel uses.
2. In Settings, turn on **Cheats**.
3. Press **A** on a game. Go to the **Cheat** line and press **A**.
4. Tick the cheats you want with **A**, then press **B**.
5. Start the game with **Boot with add-on**.

With **Remember launch** on, the cheats you chose are turned on again the next time you start that game.

## Questions and problems

**My saves are gone after installing.**
They're still on the SD card. Move the old `SAVER` folder into `SYSTEM` (see [Installing](#installing)).

**A game doesn't save.**
Open the launch menu, go to **Save type** and pick the right type instead of AUTO.

**A game crashes when started with add-ons.**
Try turning off **Fast patch engine**, or start it with **Clean boot**.

**Play time isn't counted.**
Set the date and time in Settings. Play time is added when you come back to the kernel.

**Covers don't show up.**
Run the cover tool again and check that `/SYSTEM/COVERS` has files in it. Games the database doesn't know get a generated card.

**I want the official kernel back.**
Download it from [EZ-Flash's website](https://www.ezflash.cn/download/) and install it the same way. Move your folders back out of `SYSTEM` so it finds your saves.
