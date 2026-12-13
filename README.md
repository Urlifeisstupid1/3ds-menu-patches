# Menu Tweaks

A 3DS homebrew app that turns Home Menu tweaks on and off:

- **Battery % in the status bar** (`35%`), next to the clock
- **Battery icon with 25% per bar**
- **12-hour clock** (no AM/PM: the status bar font has no A or P)

![Screenshot](https://github.com/R-YaTian/3ds-battery-patches/blob/master/doc/screenshot.png?raw=true)

Supports the **European Home Menu, system version 11.17** only.

## Use

1. Copy `menu-tweaks.3dsx` to `sd:/3ds/` and open it from the Homebrew Launcher.
2. Up/Down to pick a tweak, A to turn it on or off, X to save, START to exit.
3. Reboot. Luma's **Enable game patching** must be on (hold SELECT while powering on).

Turning everything off and saving removes the patch.

## How it works

Luma loads one `code.ips` per title, so the app carries a prebuilt patch for every combination of
switches (`romfs/patches/<n>/`, where n adds up 1 = battery %, 2 = battery icon, 4 = 12-hour clock).
Saving copies the chosen one, plus the `%` font and status bar layout when battery % is on, to
`sd:/luma/titles/0004003000009802/`. Settings are kept in `sd:/3ds/menu-tweaks.cfg`.

## Building

Needs [armips](https://github.com/Kingcom/armips) on PATH, Python 3 and devkitARM
(or Docker with the `devkitpro/devkitarm` image).

    python3 patches/gen_patches.py                     # regenerate romfs/patches
    python3 patches/check_patches.py <dumped .code>    # optional: check patches against a Home Menu dump
    make                                               # or: docker run --rm -v "$PWD":/w -w /w devkitpro/devkitarm make

| Path | What it is |
|------|------------|
| `source/main.c` | the app |
| `patches/src/` | ARM assembly for each tweak |
| `patches/romfs/` | Home Menu font with `%` and status bar layout |
| `patches/extheader_E.bin` | EU Home Menu exheader the patch is based on |
| `romfs/patches/` | generated patches bundled into the app |

## Credits

- nowrep (original battery patches)
- LittleFIve233, Trademarked69, James-Makoto
- R-YaTian (battery % next to the clock, `%` font)
