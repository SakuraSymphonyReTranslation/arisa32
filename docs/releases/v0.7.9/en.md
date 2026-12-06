[Bahasa Indonesia](id.md) | **English**

# Arisa32 v0.7.9 - D.C. II Spring Celebration & Fall in Love compatibility, 21-game detection, and transition optimization

The December 6, 2026 release adds dedicated profiles and compatibility for **D.C. II Spring Celebration \~Da Capo II Spring Celebration\~** and **D.C. II Fall in Love \~Da Capo II Fall in Love\~**, introduces Japanese/Unicode folder and original `.exe` detection across all 21 CIRCUS adv32 titles, optimizes Android ARM64 screen and save-load transitions, removes the beta label from **D.C. II To You \~Da Capo II To You\~**, and organizes archived release notes out of the repository root.

### D.C. II Spring Celebration \~Da Capo II Spring Celebration\~ (`dc2sc`)

- Adds a dedicated `dc2sc` profile (`MesProfileId::DC2SC`, MES dialect `0x3B69`) fully isolated from other game profiles, with title/script detection and automatic upgrade of existing generic library entries.
- **Title menu & story selector (`story_select.mes`)**: supports the 3-category main selector and its sub-menus, pre-label button sheet loading, and PC-accurate BGM behavior (silent on the 3-category hub, continuous sub-menu BGM without restarting when tapping heroine cards, stopping on back, and resuming the main title theme when returning to Title).
- **Visuals & UI**: fixes `1260x1080` close-up sprite alignment to match PC rendering, renders Scene Replay card titles (`0x51 + 0x45`), shows Now Playing titles in Music Mode without stacking or leaking into Extra, and uses the clean `yn_chip00.CRX` confirmation backdrop.
- **PC & Android cross-compatible saves**: reads and writes PC-format `SaveData/DC2SC00..30.dat` alongside `.dat.arisa` companions (including `system.dat` progress import, 10-page Save/Load, and ZIP export/import).
- **Route branching & transitions**: verifies choice branching and native `0x0D` screen transitions against the original PC scripts.

### D.C. II Fall in Love \~Da Capo II Fall in Love\~ (`dc2fl`)

- Adds a dedicated `dc2fl` profile (`MesProfileId::DC2FL`, MES dialects `0x9C69` and `0x6C69`), resolving system-voice label crashes and supporting all 390 `.mes` scripts, `VOICE.DAT`, and the 16-character System Voice table (`100[56]` and per-character mute `100[60..75]`).
- **Menus, Extra & Side Menu**: supports the `fl_gop_mov.mpg` opening movie and vertical title pan, `*_sys2` title callouts, the 3-category Start picker (*After Stories*, *Drama Club*, *Ultimate Battle*), 16-character Config, CG Mode, Scene Replay, 72-track Music Mode with a draggable scrollbar, and the in-game Side Menu (`advmenu.mes` for regular play and `kaiso_menu` for Scene Replay).
- **In-game transitions & audio**: adds native `0x0D` screen transitions (`13`/`14`/`20`), in-game audio opcodes `0x11` (Stop BGM) and `0x5B` (Play SE), and PC-verified story choice branching.
- **PC & Android cross-compatible saves**: supports PC-format `SaveData/DC2FL00..30.dat` (`0x2944` bytes) + `.dat.arisa` companions and `SaveData/system.dat` progress import.

### Android screen & save-load transition optimization

- Eliminates the ~1.2-second freeze at the start of save-load transitions in **D.C. II Fall in Love** and **D.C. II Spring Celebration** by starting the confirmation voice before the particle boundary without pausing the animation.
- Resets the animation clock after synchronous scene, sprite, and mask loading and caps per-frame transition steps to prevent multi-frame skips or jumps.
- Optimizes circle-particle (`0x0D` mode `14`) and feather-wipe (`mode 13`) rendering for Android ARM64 CPUs with per-40 ms tick caching, fast integer 1.2x LUT upscaling instead of floating-point bilinear passes, cached `system\eff.CRX` atlas loading, and removal of redundant full-frame buffer copies.

### 21-game detection, D.C. II To You status, and repository cleanup

- Adds Unicode NFKC normalization for official Japanese titles (full-width characters, Unicode Roman numerals, compact spacing) and original `.exe` detection across all 21 CIRCUS adv32 games, plus automatic library profile upgrades from generic entries.
- Removes the `(beta)` label from **D.C. II To You \~Da Capo II To You\~** in the supported games list.
- Moves archived `RELEASE_NOTES_v0.x.x.md` and `release_notes_v0.x.x.md` files out of the repository root into `docs/release-notes/` to keep the GitHub root tidy while preserving direct readability.

### Test coverage

- Host Java checks passed **773** profile checks (`ProfileChecks`), **356** export/import checks (`ExportChecks`), and all release-notes validations (`ReleaseNotesChecks`).
- Desktop CTest passed **47 of 48** suites (1 skipped because `DC2TY_DATA` is unset; 0 failed), including `dc2sc_menu_test`, `dc2fl_menu_test`, `dc2ty_transition_test`, `dc2pc_menu_transition_test`, and `dc2pc_flow_test`.
- On-device verification on Android 16 (API 36, iQOO Z9x 5G) confirmed story selector flow, BGM behavior, sprite alignment, Scene Replay, Music Mode, confirmation dialogs, Save/Load, and smooth transitions for D.C. II Spring Celebration and D.C. II Fall in Love.

### Android downloads

Both APKs use **versionCode 27** and support ARM64 and ARMv7 on Android 5.0 or later (API 21+).

| File | Use |
| --- | --- |
| [Arisa32-v0.7.9.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.7.9/Arisa32-v0.7.9.apk) | Regular play and in-app updates |
| [Arisa32-v0.7.9-debug.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.7.9/Arisa32-v0.7.9-debug.apk) | Debug build for testing and troubleshooting |
| [SHA256SUMS.txt](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.7.9/SHA256SUMS.txt) | SHA-256 checksums for both APKs |

Install the release APK over your existing Arisa32 installation to keep your app data. [v0.7.9 release page](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/tag/v0.7.9)
