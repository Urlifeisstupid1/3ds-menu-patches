# Menu Tweaks roadmap

Planned tweaks and what is known about each. Everything here is for the **EU HOME Menu 11.17**
(`0004003000009802`). Offsets are offsets into the decrypted `.code`, which is also what `code.ips`
patches use (load address = offset + `0x100000`).

## Done (v0.1.x)

- [x] Battery % next to the clock (R-YaTian's patch and `%` font)
- [x] Battery icon with 25% per bar
- [x] 12-hour clock (`patches/src/hour12.s`, hooks `%H` at `0x13B41C` and `%I` at `0x13B45C`)
- [x] App: toggle tweaks, save, START restarts the 3DS
- [x] Installable CIA with its own HOME Menu icon (title ID `000400000B7A3D00`)

## Files needed from an EU console

Most tweaks below edit the HOME Menu's romfs, so they need the original files (GodMode9 → mount the
HOME Menu `.app` → `romfs`):

- [ ] `hud_LZ.bin`: the status bar layout (the one in this repo is R-YaTian's edited copy, made from the JPN HOME Menu)
- [ ] `message/<language>/hud_msbt_LZ.bin`: status bar text formats (date, hours, minutes), one per language
- [ ] The layout file(s) for the bottom screen's top buttons (still to be identified, see [Top buttons](#6-top-buttons))

## 0. App rework: build the patch on the 3DS

**Why:** the app currently ships a prebuilt patch for each of the 7 on/off combinations. With the
options below (date styles, 5 steps/coins modes, icon sets, ...) that becomes hundreds of combinations.

**Plan:**
- Give every code tweak a **fixed address** in the free space (`0x20560C`–`0x206000`, 2.5 KB) so its IPS
  records never depend on which other tweaks are on. The app then joins the records of the selected
  tweaks into one `code.ips`.
- The exheader only needs the `.text` size (end of the last used block) and `mcu::HWC` when a battery
  tweak is on: the app can write that itself.
- romfs edits (`hud_LZ.bin`, `hud_msbt_LZ.bin`): the app decompresses the original (LZ11), applies the
  selected edits and recompresses. Edits are stored as small patches against the original file, not as
  whole copies.
- Keep `patches/check_patches.py` in the loop: every record still has to be checked against a dump.

## 1. Gap between date and clock

**Now:** `13/12 (Sun)23:29  90%`: the date runs into the clock.
**How:** move the date text box (`T_Date_00`) or the clock boxes (`T_TimeL_00` / `T_TimeR_00`) in the
`HudMenu_00` layout inside `hud_LZ.bin`. Probably caused by R-YaTian's layout changes for the battery %.
**Needs:** original `hud_LZ.bin`. **Difficulty:** easy.

## 2. Date style

Options: `13/12 (Sun)` (default), `13/12`, `Sun 13/12`, `Sun`, no date.
**How:** the date is built by the formatter at `0x13B0FC` from the message `lau_date` (format
`%d/%M (%w)`: `%d` day, `%M` month, `%w` weekday name). Changing the format string in
`hud_msbt_LZ.bin` changes the date. "No date" can instead skip the `T_Date_00` update in code (`0xEF470`).
**Needs:** `hud_msbt_LZ.bin` for each language. **Difficulty:** easy.

## 3. Steps / Play Coins

Options: alternate (default), steps only, coins only, both at once (`1234 · 10`), hidden. Plus the
alternating speed.
**How it works now:**
- Steps: text box `T_Walk_00`, filled by the function at `0xEF1EC` (formats the count, then sets the text at `0xEF2EC`).
- Coins: text box `T_Coin_00` and icon pane `P_Coin_00`, filled by code at `0xEF098` (reads `gamecoin.dat`).
  It plays layout animation 2 or 5 on the object at `+0x84` and sets the visibility bit at `+0xB7` of `P_Coin_00`.
- The switching between them is the layout animation **`WalkCoin`** in `HudMenu_00`.

**Plan:**
- Steps only / coins only: make `WalkCoin` hold on one side (animation edit), or stop it being played (code).
- Both at once: have the steps code also write the coin count into `T_Walk_00`, hide `T_Coin_00`.
- Hidden: hide both panes (layout visibility flags) or skip both updates in code.
- Speed: change the `WalkCoin` animation's frame timings.

**Needs:** original `hud_LZ.bin`. **Difficulty:** medium.

## 4. Status bar icons (battery, internet, others)

Replace the battery, Wi-Fi/internet and other status bar icons with new art.
**How:** the icons are textures inside `hud_LZ.bin` (`HudMenu_00`). Its animations show what is
animated: `Bat` (battery), `NetAtn` / `NetAtnCnt` / `NetMode` (internet antenna and mode), `WaitIco`,
`WhiteBlack`, `SceneIn`, `SceneIn2`, `SceneOut`, `DisAppear`. The original Photoshop source for these
textures (`res/hud_JP.psd`, `res/hud_JP.bmp`, `res/HudMenu_00.bclyt`) is in this repo's history before
commit `d3af8bf`.
**Note:** HOME Menu themes can't change these icons; only a romfs patch like this can.
**Plan:** decode the textures, make a few icon sets, let the app pick one.
**Needs:** original `hud_LZ.bin`, texture tools. **Difficulty:** medium (mostly art).

## 5. AM/PM

`11:29 PM` instead of `11:29`.
**How:** the formatter already has `%t` (AM/PM, chosen by hour < 12). The status bar font
(`Hud_JP.bcfnt`) has no `A` or `P`: add them the same way `%` was added, then add `%t` to the minutes
format in `hud_msbt_LZ.bin`. Also: an option to drop the leading zero (`1:29` vs `01:29`).
**Needs:** `hud_msbt_LZ.bin`, font editing. **Difficulty:** medium.

## 6. Top buttons

The row at the top of the bottom screen: Game Notes, Friend List, Notifications, Internet Browser,
Miiverse (Miiverse has been offline since 2017).

**What is known:**
- Their hover labels are the messages `lau_title_memo_u`, `lau_title_fri_u`, `lau_title_news_u`,
  `lau_title_web_u`, `lau_title_mvs_u`, picked by a 6-way switch on the button index at `0xE11F4`
  (index 0 = no label, then memo, friends, news, web, Miiverse; each also sets an ID in `r5`: 2, 5, 4, 6, 7, 8).
- The buttons open library applets with these IDs: Friend List `0x112`, Game Notes `0x113`, Browser
  `0x114`, Notifications `0x116`, Miiverse `0x117`. A table registering all applet IDs `0x10B`–`0x126` is
  built at `0xB2380`–`0xB28B4`.
- The code that actually launches the applet for a pressed button has **not** been found yet.

**Ideas, from most to least realistic:**
1. **Change a button's icon:** the icons are textures in a bottom-screen layout in romfs (file to be
   identified). Same approach as status bar icons.
2. **Hide a button** (e.g. Miiverse): layout visibility, possibly plus code so it can't be pressed.
3. **Point a button at another applet** (e.g. Miiverse → Camera `0x110`, or amiibo Settings `0x119`):
   find the launch code, change the applet ID it passes.
4. **Point a button at any app or homebrew** (e.g. Homebrew Launcher, FBI): needs new code to launch a
   title by ID instead of an applet. Hard; only after 3 works.
5. **Add a brand-new button:** new layout parts plus touch, draw and launch code. Not planned.

**Next step:** find the launch code (follow what happens after a button press: the label switch at
`0xE11F4` and the call to `0xD7370` after it are a starting point).

## 7. System Settings: System Update button

Idea: in System Settings → Other Settings, replace **System Update** with a button that opens Menu Tweaks.

**What is known:** System Settings is its own title (EU `0004001000022000`), so Luma can patch it the same
way as the HOME Menu (`code.ips` + romfs).

**Plan:**
1. Relabel the button and change its icon: text in System Settings' message files, image in its layout. Likely easy.
2. Make the button launch the installed Menu Tweaks CIA (title ID `000400000B7A3D00`) instead of the
   updater: needs finding what the button does in System Settings' code. Research, like the top buttons.
3. Building a whole settings menu inside System Settings is not planned (undocumented UI code).

**Note:** this removes the normal way to update. The app should be able to turn it back off.
**Needs:** System Settings dump (GodMode9: `title/00040010/00022000`, `.code`, exheader, romfs).
**Difficulty:** 1 easy, 2 hard.

## Suggested order

1. App rework (0), because every tweak below depends on it
2. Gap (1) and date style (2), once the original files are dumped
3. Steps/coins options (3)
4. AM/PM and no leading zero (5)
5. Status bar icons (4)
6. Top buttons research, then icons (6.1) and remapping (6.3)
7. System Settings button (7), after the top-button launch code is understood
