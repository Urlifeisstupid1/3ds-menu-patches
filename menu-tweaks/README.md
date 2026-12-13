# Menu Tweaks

3DS homebrew app that installs Home Menu tweaks for **European Home Menu 11.17** (title 0004003000009802):

- Battery % in the status bar (`35%`)
- Battery icon with 25% per bar
- 12-hour clock (`../src/hour12.s`)

Luma loads one `code.ips` per title, so the app ships a prebuilt patch for every combination
(`romfs/patches/<mask>/`; bit 1 = battery %, 2 = icon, 4 = 12-hour clock) and copies the chosen one to
`sd:/luma/titles/0004003000009802/`. Settings are kept in `sd:/3ds/menu-tweaks.cfg`.

## Use

Copy `menu-tweaks.3dsx` to `sd:/3ds/`, open it from the Homebrew Launcher, toggle with A, save with X,
then reboot. Luma's "Enable game patching" must be on.

## Build

    python3 gen_patches.py                      # regenerate romfs/patches (needs armips on PATH)
    python3 check_patches.py <dumped .code>     # optional: check patches against a Home Menu dump
    docker run --rm -v "$PWD":/w -w /w devkitpro/devkitarm make
