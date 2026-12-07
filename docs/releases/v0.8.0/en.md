[Bahasa Indonesia](id.md) | **English**

# Arisa32 v0.8.0 - D.S.i.F. -Dal Segno- in Future support, Dal Segno camera & effect fixes, and D.C.4 confirmation checkmark

The December 7, 2026 release adds a dedicated profile and full compatibility for **D.S.i.F. -Dal Segno- in Future** (`dalsegno_if`, MES dialect `0xA1A1`), brings **D.S. -Dal Segno-** (`0x9F9A`) camera locking, sprite placement, transitions, screen shake, and dialogue animations in line with PC `DSAO.exe`, and renders the native checkmark sprite on confirmation dialogs in **D.C.4 Da Capo 4** and **D.C.4 Plus Harmony**.

### D.S.i.F. -Dal Segno- in Future (`dalsegno_if`)

- Adds a dedicated `dalsegno_if` profile (`MesProfileId::DalSegnoInFuture`, MES dialect `0xA1A1`, `DSIF.EXE`) isolated from **D.S. -Dal Segno-** (`0x9F9A`), with full title, script, and `AdvData` detection.
- **Native UI & navigation**: supports Title, Extra, aspect-preserving CG Gallery, Config, Save/Load with `64x36` slot preview thumbnails and `x + 80` text alignment, and native `MESWIN.CRX` choice buttons.
- **Backlog & scrolling**: adds all 4 scroll arrow buttons (`⏫`, `▲`, `▼`, `⏬`), an always-visible gear scroll thumb, and tap-to-jump scrollbar track navigation.
- **Scenario Replay**: fixes natural replay exit via `sce_end.mes`, supports `bank 93` skip-confirmation flags, draws dimmed disabled icons for `Q.S`, `Q.L`, `Save`, and `Load` from `MESWIN.CRX` sheet `29` (`y = 182`), and keeps the **Config** gear button active so opening and closing Config returns seamlessly to the active replay line.
- **Music Mode**: supports all 40 tracks, volume sliders, loop modes (`1ループ`, `全ループ`, `ランダム`), favourite playlist filtering (`お気に入り`), and removes the duplicate synthetic divider so only the single native `MUSICBACK` underline is shown.
- **Audio, effects & camera**: adds the 36-track `DSIF.EXE` BGM loop-point table (`bgm_loop_for_dsif`) with `0x67 (mode < 2)` looping, fast and slow camera zoom (`0x8F`/`0x93`) preserving `:n` CG swaps, `0x0F` screen transitions (black fade-out/fade-in, mask wipes, screen break), screen shake and flash (`0x0F 3/4/6/17`), sprite hop/shiver reactions (`0x0F 51/52`), dialogue bounce (`@bt`/`@by`), cut-ins (`0x82`), and `PCK` effects.

### D.S. -Dal Segno- (`dalsegno`)

- **Camera lock & accurate sprite placement across all characters (`slot 0..3`)**: implements the native `DSAO.exe [+0x15F0C]` camera lock (`ds_camera_locked_`) and deferred `0x8E` batch flushing so subsequent `0x7E (mode & 0x10)` writes no longer shrink close-up sprites or enlarge sprites after zoom-out, persisted in save-state v16 while keeping v13–v15 saves compatible.
- **Zoom duration, transitions & effects matching `DSAO.exe`**: wires camera duration opcode `0x8A`, keeps slow zooms (`8E 1`) gliding smoothly across dialogue advances without snapping, and completes `0x0E` transitions (`0E 1` fade-in from black, `0E 2` fade-out to black, `0E 5` finish transition, `0E 3/4/6/17` white flash and screen shake, `0E 51/52` sprite reactions) alongside `@bt`/`@by` dialogue sprite animations.
- **Choice UI & Backlog**: renders native `MESWIN.CRX` choice buttons and keeps the Backlog scroll gear thumb always visible with track-tap scrolling.

### D.C.4 Da Capo 4 & D.C.4 Plus Harmony

- **"Don't ask again" confirmation checkbox**: renders the native light-blue checkmark sprite from `ADVMENUCHIP.CRX` (`725, 60`, `35x29`) over the white checkbox (`435, 180`) when checked, shows the cyan highlight (`587, 180`) only while hovered or pressed, clears Android touch hover on finger-up, and saves `bank 93` suppression preferences when confirmed with **YES**.

### Test coverage

- Desktop CTest passed **47 of 48** suites (1 skipped because `DC2TY_DATA` is unset; 0 failed), including new regression tests for Dal Segno camera locking/transitions/effects (`dalsegno_camera_lock_and_effects`), DSIF replay toolbar and Config resume (`dalsegno_motion_test`), and DC4/DC4PH confirmation checkmark rendering (`dc4_checkbox_rendering` in `confirm_dialog_test`).
- Release notes validation (`ReleaseNotesChecks`) passed across all Indonesian and English documents.
- On-device verification on Android 16 (API 36, iQOO Z9x 5G) confirmed D.S.i.F. -Dal Segno- in Future, D.S. -Dal Segno-, D.C.4 Da Capo 4, and D.C.4 Plus Harmony.

### Android downloads

Both APKs use **versionCode 28** and support ARM64 and ARMv7 on Android 5.0 or later (API 21+).

| File | Use |
| --- | --- |
| [Arisa32-v0.8.0.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.0/Arisa32-v0.8.0.apk) | Regular play and in-app updates |
| [Arisa32-v0.8.0-debug.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.0/Arisa32-v0.8.0-debug.apk) | Debug build for testing and troubleshooting |
| [SHA256SUMS.txt](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.0/SHA256SUMS.txt) | SHA-256 checksums for both APKs |

Install the release APK over your existing Arisa32 installation to keep your app data. [v0.8.0 release page](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/tag/v0.8.0)
