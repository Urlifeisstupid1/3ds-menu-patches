# Menu Tweaks roadmap

Offsets are for the **EU HOME Menu 11.17** (`0004003000009802`), into the decrypted `.code`, which is also
what `code.ips` patches use (load address = offset + `0x100000`). The US HOME Menu (`0004003000008F02`)
has the same code at other offsets: `patches/gen_patches.py` keeps both regions' addresses.

## Next

- [ ] Test US support on a US console (start with Low battery: Red)
- [ ] Japanese HOME Menu: needs a decrypted Japanese HOME Menu `.app` (see README: Help wanted)
- [ ] Status bar icons (section 1)
- [ ] Top buttons (section 2)
- [ ] System Settings button (section 3)
- [ ] Steps and coins both at once (`1234 · 10`), only possible with the date hidden: there's no room for a
      5-digit step count plus coins next to the date

## 1. Status bar icons (battery, internet, others)

Replace the battery, Wi-Fi/internet and other status bar icons with new art.
**How:** the icons are textures inside `hud_LZ.bin` (`HudMenu_00`). Its animations show what is
animated: `Bat` (battery), `NetAtn` / `NetAtnCnt` / `NetMode` (internet antenna and mode), `WaitIco`,
`WhiteBlack`, `SceneIn`, `SceneIn2`, `SceneOut`, `DisAppear`. The original Photoshop source for these
textures (`res/hud_JP.psd`, `res/hud_JP.bmp`, `res/HudMenu_00.bclyt`) is in this repo's history before
commit `d3af8bf`.
**Note:** HOME Menu themes can't change these icons; only a romfs patch like this can.
**Plan:** decode the textures, make a few icon sets, let the app pick one.
**Difficulty:** medium (mostly art).

## 2. Top buttons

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

**Next step:** find the launch code (follow what happens after a button press: the label switch at
`0xE11F4` and the call to `0xD7370` after it are a starting point).

## 3. System Settings: System Update button

Idea: in System Settings → Other Settings, replace **System Update** with a button that opens Menu Tweaks.

**What is known:** System Settings is its own title (EU `0004001000022000`), so Luma can patch it the same
way as the HOME Menu (`code.ips` + romfs).

**Plan:**
1. Relabel the button and change its icon: text in System Settings' message files, image in its layout. Likely easy.
2. Make the button launch the installed Menu Tweaks CIA (title ID `000400000B7A3D00`) instead of the
   updater: needs finding what the button does in System Settings' code. Research, like the top buttons.

**Note:** this removes the normal way to update. The app should be able to turn it back off.
**Needs:** System Settings dump (GodMode9: `title/00040010/00022000`, `.code`, exheader, romfs).
**Difficulty:** 1 easy, 2 hard.

