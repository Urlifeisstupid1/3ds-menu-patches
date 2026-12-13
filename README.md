# Menu Tweaks

> **⚠️ Europe only.** Menu Tweaks works only on **European (EUR) 3DS consoles** running system version **11.17**.
> It will refuse to run on US, Japanese or other consoles. See [Help wanted: US and Japanese versions](#help-wanted-us-and-japanese-versions).

## What is this?

Menu Tweaks is a homebrew app for hacked 3DS consoles (Luma3DS) that changes how the HOME Menu's
status bar (the bar at the top of the screen with the clock and battery) looks. Pick the tweaks you want
in the app, reboot, and they're applied. Nothing on the console itself is changed: everything is a
patch file on the SD card that Luma applies while the HOME Menu loads, so it is easy to undo.

Tweaks:

- **Battery % in the status bar** (`35%`), next to the clock. Normally the 3DS only shows a battery icon.
  The status bar uses its own small font that has no `%` sign, so this tweak also installs a version of that
  font with `%` added.
- **Battery icon with 25% per bar.** Each bar of the battery icon stands for 25% of the charge.
- **12-hour clock**, for example `1:35` instead of `13:35`. There's no AM/PM, because the status bar font
  has no `A` or `P`.

![Screenshot](https://github.com/R-YaTian/3ds-battery-patches/blob/master/doc/screenshot.png?raw=true)

### Requirements

- A European 3DS / 2DS / New 3DS / New 2DS on system version 11.17
- [Luma3DS](https://github.com/LumaTeam/Luma3DS) custom firmware with the Homebrew Launcher

## Roadmap

Planned tweaks (steps/coins options, date style, status bar icons, AM/PM, top buttons) and research notes are in [ROADMAP.md](ROADMAP.md).

## Use

**Install it** in one of two ways:
- **CIA (recommended):** install `menu-tweaks.cia` with FBI. Menu Tweaks then has its own icon on the HOME Menu.
- **3DSX:** copy `menu-tweaks.3dsx` to `sd:/3ds/` and open it from the Homebrew Launcher.

Then:
1. Up/Down to pick a tweak, A to turn it on or off, X to save.
2. Press START to restart the 3DS and apply. Luma's **Enable game patching** must be on (hold SELECT while powering on).

Turning everything off and saving removes the patch.

## How it works

Luma loads one `code.ips` per title, so the app carries a prebuilt patch for every combination of
switches (`romfs/patches/<n>/`, where n adds up 1 = battery %, 2 = battery icon, 4 = 12-hour clock).
Saving copies the chosen one, plus the `%` font and status bar layout when battery % is on, to
`sd:/luma/titles/0004003000009802/`. Settings are kept in `sd:/3ds/menu-tweaks.cfg`.

## Building

Needs [armips](https://github.com/Kingcom/armips) on PATH, Python 3 and devkitARM
(or Docker with the `devkitpro/devkitarm` image). The CIA also needs
[makerom](https://github.com/3DSGuy/Project_CTR) and [bannertool](https://github.com/diasurgical/bannertool) on PATH.

    python3 patches/gen_patches.py                     # regenerate romfs/patches
    python3 patches/check_patches.py <dumped .code>    # optional: check patches against a Home Menu dump
    make                                               # or: docker run --rm -v "$PWD":/w -w /w devkitpro/devkitarm make
    make cia                                           # after make; builds menu-tweaks.cia
    python3 meta/make_art.py                           # optional: redraw icon, banner and banner sound

| Path | What it is |
|------|------------|
| `source/main.c` | the app |
| `patches/src/` | ARM assembly for each tweak |
| `patches/romfs/` | Home Menu font with `%` and status bar layout |
| `patches/extheader_E.bin` | EU Home Menu exheader the patch is based on |
| `romfs/patches/` | generated patches bundled into the app |
| `meta/` | CIA icon, banner, banner sound and makerom settings (`app.rsf`) |

## Help wanted: US and Japanese versions

The patches modify the HOME Menu's code at exact locations, and those locations are different in the
US and Japanese HOME Menus. To make US and JPN versions I need these files dumped from a console of that
region, on system version **11.17**:

1. The **decrypted HOME Menu code** (`.code`)
2. The **decrypted exheader** (`DecryptedExHeader.bin`)
3. From the HOME Menu's romfs: **`hud_LZ.bin`** and the **`font/Hud*.bcfnt`** files

All of them can be dumped with GodMode9: in `[1:] SYSNAND CTRNAND` → `title` → `00040030` → `00008f02` (US)
or `00008202` (JPN) → `content`, press A on the `.app` file and use **NCCH image options**
(*Extract .code*, and *Mount image to drive* for the exheader and romfs). There is also a
[guide for dumping the HOME Menu](https://3ds.codeberg.page/homemenu/).

If you're willing to help, **I'd really appreciate a message on Discord: `@urlifeisstupid_alt`**.
Please don't upload these files publicly: they're Nintendo's code. Send them privately instead.

## Credits

- nowrep (original battery patches)
- LittleFIve233, Trademarked69, James-Makoto
- R-YaTian (battery % next to the clock, `%` font)
