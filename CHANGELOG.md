# Changelog

## 0.4

### New
- **US consoles** are supported, as well as EU consoles. Not tested on a real US console yet: if your HOME Menu crashes at boot, hold SELECT while turning the 3DS on, turn off "Enable game patching" in the Luma menu, and delete `sd:/luma/titles/0004003000008F02/` on a PC.
- **Low battery option:** the last battery bar turns red at 5% or less (Orange or Red).
- **Clock colon option:** the colon between hours and minutes blinks or is always on.
- **The battery %** now updates every second.
- **8 languages:** English, French, German, Italian, Spanish, Dutch, Portuguese and Russian, picked from the console's language.
- **In-app updates:** when a new version is out, press Y (or tap the Update tab).
- **Reapply popup:** after an update that changed the patches, the app offers to reapply them.
- **Luma warning:** the app tells you when Luma's "Enable game patching" is off, and how to turn it on.
- A new icon and a spinning 3D banner.

### Changed
- **The preview** reads your console's own HOME Menu files and shows its real network, StreetPass, steps and battery icons, matched to a real console.
- Options are listed left to right, in the order they appear on the status bar.
- Changed settings are underlined, and "Not saved yet." shows until you save.
- START asks again before quitting with unsaved changes.
- Each value shows where a tap goes: the left half goes back, the right half goes on.
- "Steps/coins swap" is now "Swap speed".
- FBI now shows the right version number (it showed 0.0.0).

### Fixed
- The battery icon updates right after unplugging the charger (it could stay wrong for up to 30 seconds).
- A failed battery reading no longer makes the battery % show 100%.
- A failed install no longer leaves half the patches behind, which could crash the HOME Menu at boot.
- On a console that isn't supported, X removes any patches left from before.

