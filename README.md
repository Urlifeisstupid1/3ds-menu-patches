# Menu Tweaks

![Menu Tweaks: three example status bars, rendered by the app's preview from HOME Menu files](meta/promo.png)

> **Europe and US only.** Menu Tweaks works on **European (EUR) and US (USA) 3DS consoles** running system
> version **11.17**. **US support is untested on hardware.** It won't change anything on Japanese or other
> consoles; for Japanese, see
> [Help wanted: Japanese version](#help-wanted-japanese-version).

## What is this?

Menu Tweaks is a homebrew app for hacked 3DS consoles (Luma3DS) that changes how the HOME Menu's
status bar (the bar at the top of the screen with the clock and battery) looks. Pick the tweaks you want
in the app, reboot, and they're applied. Nothing on the console itself is changed: everything is a
patch file on the SD card that Luma applies while the HOME Menu loads, so it is easy to undo.

Tweaks:

| Option | Choices |
|--------|---------|
| Steps/coins | Alternate, Steps only, Coins only, Hidden |
| Steps/coins swap | Every 6 s, 12 s or 24 s |
| Date | Default, No weekday (`13/12`), Weekday only (`Sun`), Hidden |
| Clock | 24-hour, 12-hour, 12-hour am/pm (`11:29pm`; needs a Date setting other than Default, to make room) |
| Hour zero | Language default, Always (`09`), Never (`9`) |
| Clock colon | Blinks, Always on |
| Battery % | Off, On (`35%` next to the clock; installs a status bar font with `%` added) |
| Battery icon | Normal, 25% per bar |
| Low battery | Orange, Red (the last battery bar is red at 5% or less) |

Installing any of these also fixes the missing gap between the date and the clock (`(Sun)23:29`) that
the battery % layout caused.

### Requirements

- A European or US 3DS / 2DS / New 3DS / New 2DS on system version 11.17
- [Luma3DS](https://github.com/LumaTeam/Luma3DS) custom firmware with the Homebrew Launcher

## Roadmap

Planned tweaks (status bar icons, top buttons) and research notes are in [ROADMAP.md](ROADMAP.md).

## Use

**Install it** in one of two ways:
- **CIA (recommended):** install `menu-tweaks.cia` with FBI. Menu Tweaks then has its own icon on the HOME Menu.
  Or in FBI, choose **Remote Install** > **Scan QR Code** and scan this; it always installs the latest release:

  ![QR code for the latest menu-tweaks.cia](meta/qr.png)
- **3DSX:** copy `menu-tweaks.3dsx` to `sd:/3ds/` and open it from the Homebrew Launcher.

Then:
1. Tap the left or right half of an option's value on the bottom screen (or use the D-Pad and A) to change it. The top screen shows a
   preview of the status bar.
2. Tap **Save & restart** (or press X): the 3DS restarts with the new settings. START or **Quit** leaves
   without saving. Luma's **Enable game patching** must be on (hold SELECT while powering on).
3. After updating the app, save once more to install the new version's files. The app tells you when an
   update changed them ("The patches changed: press X to reapply").

**Updates:** when connected to the internet, the app checks GitHub for a newer release at start. If there is
one, it says so at the bottom of the top screen: press Y to download and install it (the CIA, or the 3DSX
when started from the Homebrew Launcher). The CIA restarts into the new version by itself.

**Languages:** the app and its status bar preview follow the console's language: English, French, German,
Italian, Spanish, Dutch, Portuguese or Russian. On US consoles, the preview's HOME Menu texts are
English for German, Italian, Dutch and Russian, which the US HOME Menu doesn't have.

Turning everything off and saving removes the patch.

## How it works

Luma applies a `code.ips` and replacement romfs files from `sd:/luma/titles/0004003000009802/` (US:
`0004003000008F02`) when the HOME Menu starts. The app carries none of the HOME Menu's own files (except its exheader): when you save,
it reads them from your console's HOME Menu and applies the changes it carries in its own `romfs/`:

- `code.ips`: joins the pieces in `romfs/code/` for the code tweaks you picked (each has its own fixed place
  in the HOME Menu's free space, so any combination works), plus `exheader.bin` (US: `romfs/code_us/` and
  `exheader_us.bin`)
- `romfs/hud_LZ.bin` (status bar layout): the console's, with `romfs/hud.dif`, then the patches from
  `romfs/hud/` for your choices
- `romfs/message_hud/<language>/hud_msbt_LZ.bin` (status bar texts): the console's, with the diff from
  `romfs/msbt/` for your choices
- `romfs/font/Hud_JP.bcfnt`: the console's status bar font with `romfs/font.dif` (R-YaTian's font with `%`)

The status bar preview at the top of the app is drawn from the same layout textures and font, read from the
console at start. A diff checks the file it is applied to, so a different HOME Menu version is refused.

Settings are kept in `sd:/3ds/menu-tweaks.cfg`.

## Building

Needs [armips](https://github.com/Kingcom/armips) on PATH, Python 3, and devkitARM (with citro2d)
(or Docker with the `devkitpro/devkitarm` image). The CIA also needs
[makerom](https://github.com/3DSGuy/Project_CTR) and [bannertool](https://github.com/diasurgical/bannertool) on PATH, and Python 3 (`meta/setver.py` writes the version into the CIA).

    python3 patches/gen_patches.py <EU romfs> [<US romfs>]  # regenerate romfs/ from your own HOME Menu dumps (11.17)
    python3 patches/check_patches.py <dumped .code> [us]     # optional: check code tweaks against a dump
    make                                               # or: docker run --rm -v "$PWD":/w -w /w devkitpro/devkitarm make
    make cia                                           # after make; builds menu-tweaks.cia
    python3 meta/make_art.py                           # optional: redraw icon, banner and banner sound (Pillow)

| Path | What it is |
|------|------------|
| `source/` | the app (`hudfile.h`: LZ11, diffs and patches; `statusbar.h`: the preview's pictures; `release.h`: reading GitHub's release answer) |
| `patches/src/` | ARM assembly for each code tweak |
| `patches/fork/` | R-YaTian's status bar layout and `%` font, as diffs from the HOME Menu's |
| `patches/gen_patches.py` | builds `romfs/` |
| `patches/ctrfmt.py` | LZ11, DARC, MSBT and diff helpers |
| `patches/tev_dump.py` | prints the status bar layout's materials and their colour steps (TEV), which the preview follows |
| `patches/check_patches.py`, `patches/test_*.c`, `patches/test_battery.py` | checks (the battery test runs the assembly in the `unicorn` CPU emulator, `pip install unicorn`) |
| `patches/extheader_E.bin`, `extheader_U.bin` | EU and US HOME Menu exheaders |
| `romfs/` | generated files bundled into the app |
| `meta/` | CIA icon, banner and banner sound (`make_art.py`), makerom settings, and the 3D spinning banner model `banner.cgfx` (rebuilt with `bannergen/`, see its README) |

## Help wanted: Japanese version

The patches modify the HOME Menu's code at exact locations, and those locations are different in each
region's HOME Menu. To make a Japanese version I need the **whole HOME Menu**, decrypted, from a
Japanese console on system version **11.17**. Please send the whole file, not files taken out of it
(such as `.code` or `hud_LZ.bin` alone): I need all of it. With GodMode9:

1. Hold **START** while powering on to open GodMode9.
2. Go to `[1:] SYSNAND CTRNAND` → `title` → `00040030` → `00008202` → `content`.
3. Press A on the `.app` file (the biggest, if there are several), then **NCCH image options…** →
   **Decrypt file (0:/gm9/out)**.
4. Power off, put the SD card in your PC, and send me the decrypted `.app` from `gm9/out/` (about 3–4 MB).

Your system version is shown at the bottom right of System Settings (for example `11.17.0-50E`).

There is also a [guide for dumping the HOME Menu](https://3ds.codeberg.page/homemenu/).

If you're willing to help, **I'd really appreciate a message on Discord: `@urlifeisstupid_alt`**.
Please don't upload this file publicly: it's Nintendo's. Send it privately instead.

## Credits

- nowrep (original battery patches)
- LittleFIve233, Trademarked69, James-Makoto
- R-YaTian (battery % next to the clock, `%` font)
- [curl](https://curl.se/) and [Mbed TLS](https://github.com/Mbed-TLS/mbedtls) for updates, with Mozilla's
  root certificates (`romfs/cacert.pem`, from [certifi](https://github.com/certifi/python-certifi), MPL 2.0)
- ankushKun's [3dsDL](https://github.com/ankushKun/3dsDL), whose system-software look the app's screens follow
