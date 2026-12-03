# Art Book Kernel for EZ-Flash Omega DE

> **Unofficial.** This is a fan-made kernel. It is not made, supported or endorsed by EZ-Flash. Use it at your own risk; you can always [go back to the official kernel](#going-back-to-the-official-kernel).
>
> **Only tested on an Omega Definitive Edition, Rev B.** It should work on Rev A, but nobody has checked yet.

A new look and new features for the EZ-Flash Omega Definitive Edition. Instead of a plain file list you get a game library with box art, game details, play time, favorites and more, all while keeping everything the official kernel does: saves, cheats, save states, sleep, the game clock and NOR flash.

It's based on the official EZ-Flash kernel (K1.06). Your games, saves and cart work the same way as before.

<!-- Screenshots go here (see the to-do list) -->

## Features

- **Game browser with covers.** The list is on the left, the selected game's box art on the right. Games without a cover get a neat generated card.
- **Game details.** Press **RIGHT** on a game to see its cover, title, year, genre, developer, your rating, play time, when you last played it and whether it has a save.
- **Star ratings.** Rate games from 0 to 5 stars on the details page with **L** and **R**.
- **Play time and stats.** The cart keeps track of how long and how often you play each game. **Play stats** in the Start menu shows your totals and most played games.
- **Favorites.** Press **SELECT** on a game to mark it with a star. Find all of them under **Favorites** in the Start menu.
- **Recently played.** The last games you played, in the Start menu.
- **Genre & year.** Browse your whole card by genre or by year. Press **SELECT** in that view to switch.
- **Random game.** Can't decide? Let the cart pick one.
- **Resume.** Hold **A** while you switch the console on to jump straight back into the last game you played.
- **Jump by letter.** **L** and **R** jump to the previous or next letter in the list.
- **Remember launch.** Optionally, each game remembers how you started it last time (clean or with add-ons) and which cheats you had on.
- **Save backups.** Every time you start a game, the last 5 versions of its save are kept in `/BACKUP/SAVER`.
- **Save protection.** If a game's save ever comes back empty while the SD card still has one, the cart asks before overwriting it.
- **Boot intro.** Choose whether games start with the Game Boy logo animation. Hold **L** when starting a game to do the opposite.
- **Tidy SD card.** The kernel's own folders are hidden from the game list.
- **Everything from the official kernel.** Soft reset, save states, sleep, cheats, the game clock, NOR flash, firmware updates and all the save types.

## Installing

1. Download `ezkernelnew.bin` from the [latest release](../../releases/latest).
2. **Coming from the official kernel?** The Art Book kernel keeps its files in a `SYSTEM` folder. On your SD card, create a folder called `SYSTEM` and move your `SAVER`, `RTS`, `PATCH`, `CHEAT` and `IMGS` folders into it, so you get `/SYSTEM/SAVER` and so on. Otherwise your saves won't be found.
   **Coming from SimpleDE?** Your folders are already in the right place.
3. Copy `ezkernelnew.bin` to the root of the SD card.
4. Put the SD card in the cart and switch the console on. The cart installs the new kernel by itself.

More details are in the [manual](docs/MANUAL.md#installing).

## Covers and game info

The box art and game details come from a small program you run on your computer with the SD card plugged in. It looks up each game and downloads its cover and details (title, year, genre, developer).

```
python tools/covers/make_covers.py E:\
```

Replace `E:\` with your SD card's drive. It needs [Python](https://www.python.org/) and Pillow (`pip install pillow`). See the [manual](docs/MANUAL.md#covers-and-game-info) for more.

## Buttons

| In the game list | |
|---|---|
| **A** | Start the game, or open the folder |
| **B** | Back to the folder above |
| **START** | Menu: favorites, recent, genre & year, random, stats, settings |
| **SELECT** | Add to or remove from favorites |
| **RIGHT** | Game details |
| **L / R** | Jump to the previous / next letter |
| **L + A** | Multiboot (send a game to a second console) |
| **Hold A at power-on** | Resume the last game |

## Going back to the official kernel

Download the official kernel from [EZ-Flash's website](https://www.ezflash.cn/download/) and install it the same way. Your saves stay where they are; just move the folders back out of `SYSTEM` if you want the official kernel to find them.

## More

- [Manual](docs/MANUAL.md): every screen and setting explained
- [Building from source](docs/BUILDING.md)
- [Technical notes](docs/TECHNICAL.md): SD card layout, file formats and how things work inside
- [Hardware test ROM](tools/hwtest/README.md): checks the cart and the kernel

## License

Free to use, change and share, under the [Apache License 2.0](LICENSE). See [NOTICE](NOTICE) for credits: the original kernel is by EZ-Flash, and some ideas and code come from SimpleDE.

## To do

- [ ] Add photos of the kernel running on a real Game Boy Advance (the emulator screenshots don't do it justice)
- [ ] Test on a Rev A cart
- [ ] Test the save protection question with a game that can erase its whole save
- [ ] Test remembered cheats with real `.cht` files
- [ ] Test game descriptions (`desc=` lines) on the details page
- [ ] Check the install steps on a cart coming from the official kernel
- [ ] Move the official kernel's folders (`SAVER`, `RTS`, `PATCH`, `CHEAT`, `IMGS`) into `SYSTEM` automatically on first start, instead of by hand
- [ ] Hardware test ROM: exact timing tests, a 32 MB version, and a guided test of in-game features
- [ ] Maybe later: game patches (IPS/UPS) picked from the launch menu, with a separate save per patch
