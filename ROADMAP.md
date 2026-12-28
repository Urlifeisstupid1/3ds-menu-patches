# Menu Tweaks roadmap

Planned tweaks and what is known about each. Offsets are for the **EU HOME Menu 11.17**
(`0004003000009802`), into the decrypted `.code`, which is also what `code.ips` patches use
(load address = offset + `0x100000`). The US HOME Menu 11.17 (`0004003000008F02`) has the same code at
other offsets: `patches/gen_patches.py` keeps both regions' addresses.

## Done (v0.1.x)

- [x] Battery % next to the clock (R-YaTian's patch and `%` font)
- [x] Battery icon with 25% per bar
- [x] 12-hour clock (`patches/src/hour12.s`, hooks `%H` at `0x13B41C` and `%I` at `0x13B45C`)
- [x] App: toggle tweaks, save, START restarts the 3DS
- [x] Installable CIA with its own HOME Menu icon (title ID `000400000B7A3D00`)

## Done (v0.2)

- [x] App builds the patch on the 3DS (section 0)
- [x] Gap between date and clock (section 1): date 3 px left, clock 2 px right
- [x] Date style (section 2): Default, No weekday, Weekday only, Hidden
- [x] Hour leading zero: Default, Always, Never (`lau_hours` set to `%I` or `%H`)
- [x] Steps/coins (section 3): Alternate, Steps only, Coins only, Hidden; swap every 6/12/24 s
- [x] am/pm (section 5): Clock "12-hour am/pm" shows `11:29pm`

## Done (v0.3)

- [x] New look: citro2d UI in the style of the console's system software
- [x] Live status bar preview (time, Wi-Fi, battery, steps and coins)
- [x] HOME Menu files read from the console, not shipped with the app
- [x] Shows the console's region; says when it isn't supported

## Done (v0.4)

- [x] US HOME Menu (untested on a US console)
- [x] Low battery: the last bar is red at 5% or less
- [x] Clock colon: blinks or always on
- [x] Battery % updates every second
- [x] 8 languages, in-app updates, reapply popup after an update, warning when Luma's game patching is off
- [x] Preview with the console's real network, StreetPass, steps and battery icons
- [x] New icon and spinning 3D banner

## Next

- [ ] Test US support on a US console (start with Low battery: Red)
- [ ] Japanese HOME Menu (see README: Help wanted)
- [ ] Status bar icons (section 4)
- [ ] Top buttons research (section 6)
- [ ] Steps and coins both at once, when the date is hidden (section 3)
- [ ] System Settings button (section 7)

## Files needed from a console

Most tweaks below edit the HOME Menu's romfs, so they need the original files (GodMode9 → mount the
HOME Menu `.app` → `romfs`):

- [x] Decrypted EU HOME Menu `.app` (has `hud_LZ.bin`, `message_hud/*/hud_msbt_LZ.bin` and everything else)
- [x] Decrypted US HOME Menu `.app`
- [ ] Decrypted Japanese HOME Menu `.app`
- [ ] System Settings `.app` (for section 7)

## 0. App rework: build the patch on the 3DS (done)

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

## 1. Gap between date and clock (done)

**Now:** `13/12 (Sun)23:29  90%`: the date runs into the clock.
**How:** move the date text box (`T_Date_00`) or the clock boxes (`T_TimeL_00` / `T_TimeR_00`) in the
`HudMenu_00` layout inside `hud_LZ.bin`. Probably caused by R-YaTian's layout changes for the battery %.
**Findings:** R-YaTian's layout only changes 21 bytes of `HudMenu_00.bclyt` (pane positions/sizes) compared
with the EU original. Its date box ends at x=76, where the hours box starts, and `23` fills that box
(digits are 10 px), so there is no gap. The clock can't move far right: `29  90%` / `29 100%` (59 / 63 px;
the `%` glyph is 19 px) must end by x=168, where the battery icon starts.

## 2. Date style (done)

Options: `13/12 (Sun)` (default), `13/12`, `Sun 13/12`, `Sun`, no date.
**How:** the date is built by the formatter at `0x13B0FC` from the message `lau_date` (format
`%d/%M (%w)`: `%d` day, `%M` month, `%w` weekday name). Changing the format string in
`hud_msbt_LZ.bin` changes the date. "No date" can instead skip the `T_Date_00` update in code (`0xEF470`).
**Needs:** `hud_msbt_LZ.bin` for each language. **Difficulty:** easy.

## 3. Steps / Play Coins (done, except both at once)

Options: alternate (default), steps only, coins only, both at once (`1234 · 10`), hidden. Plus the
alternating speed. **Done except "both at once"**: there's no room for a 5-digit step count plus coins
next to the date; possible when the date is hidden.

`WalkCoin` is a 360-frame loop: `P_Walk_00` alpha 255→0 at frames 67–90 and back at 270–292; `P_Coin_00`
0→255 at 90–112 and back at 247–270. The modes set those alpha keys; the speed scales their frames and the
loop length (only slower, because the same animation also has antenna/battery effects in frames 20–220).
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

## 5. AM/PM (done)

`11:29 PM` instead of `11:29`.
**How:** the formatter already has `%t` (AM/PM, chosen by hour < 12). The status bar font
(`Hud_JP.bcfnt`) has no `A` or `P`: add them the same way `%` was added, then add `%t` to the minutes
format in `hud_msbt_LZ.bin`. Also: an option to drop the leading zero (`1:29` vs `01:29`).
**Findings:** `%t` looks up messages labelled `am` and `pm` (strings at `0x13B50C`), which the status bar
message files don't have, so they must be added to every language's `hud_msbt_LZ.bin` (LBL1 hash table +
TXT2 + ATR1). The font has `a` and `m` but no `p`, `A` or `P`; it has 3 sheets of 4×7 cells (15×17 px,
format 9). **Room:** `29pm 100%` is 20 px wider than `29 100%`, so the clock and date move 20 px left,
which only fits with a shorter date (No weekday / Weekday only / Hidden).
**Done:** lowercase `am`/`pm`. Nothing in the font is replaced: `p` is mapped to the Cyrillic `р` glyph in the font's `%`–`x` table,
which looks the same (one table entry changed; adding it to the last CMAP block does not work, the 3DS stops at the table). The minutes box is widened 20 px so the text does not wrap. `am`/`pm` messages are added to every language and
`lau_minutes` becomes `%m%t`. The battery % code now appends after the end of the minutes text instead
of at a fixed spot.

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
1. **Change a button's icon:** the icon images are in `common_LZ.bin`: `LncApltPictMemo_00`,
   `LncApltPictFrd_00`, `LncApltPictNews_00`, `LncApltPictWeb_00`, `LncApltPictOlv_00` (Miiverse),
   `LncApltPictEbird_00`, `LncApltPictHome_00` (`.bclim`). The bottom-screen layouts are in `launcher_LZ.bin`
   (`LncBase_D_01.bclyt`, `LncBtmBtn_02.bclyt`, ...). Same approach as status bar icons.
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

1. Status bar icons (4)
2. Top buttons research, then icons (6.1) and remapping (6.3)
3. System Settings button (7), after the top-button launch code is understood
