[Bahasa Indonesia](id.md) | **English**

# Arisa32 v0.8.8 (Christmas Update) - D.C. White Season & D.C. Summer Vacation Support, D.C.1 Fandisk Minigames, and D.C.4 / Plus Harmony Choice UI Fix

> [!IMPORTANT]
> **Users on v0.8.5 or older must still uninstall first:** Starting with **v0.8.6**, official Arisa32 release APKs use a dedicated release signing key (RSA-4096). If you are already on **v0.8.6** or **v0.8.7**, you can update to **v0.8.8** directly without uninstalling. If you are still on **v0.8.5 or older**, back up your saves first (via **Cloud Save** or **Export Saves**), uninstall the older app, and then install **Arisa32 v0.8.8**.

Merry Christmas Eve! Arisa32 **v0.8.8 (Christmas Update)** introduces support for **`D.C. White Season`** (`dcws`) and **`D.C. Summer Vacation`** (`dcsv`), initial playable implementations of the D.C.1 fandisk minigames (**After Banana 1 & 2**, **Pinball & Hanabi**, and **Circus Party**), and fixes toolbar/side-menu interaction during choice screens in **`D.C.4`** and **`D.C.4 Plus Harmony`**.

### New Support: D.C. White Season (`dcws`) & D.C. Summer Vacation (`dcsv`)

- **Game profiles, detection & native `0x292C` save format**: automatic recognition for `D.C. White Season` and `D.C. Summer Vacation` using PC-compatible `.dat` & `.dat.arisa` save naming, chibi stamps, and matching date/scenario formatting.
- **D.C.1 Fandisk gameplay & UI fixes**: fixed side menu behavior in normal play and Scene Replay, protagonist custom name input, `D.C. Summer Vacation` title transition, clearing lingering character sprites when returning to the title screen, Config / CG Mode / Scene Replay UI polish, and full voice playback before video transitions.
- **D.C.1 Fandisk Minigames (Stages M1–M3, further refinements planned)**:
  - **After Banana 1 (`dcws`) & After Banana 2 (`dcsv`)**: 2-finger multitouch controls, manual `FIRE` button, transform shield mode (`BANANA` / `ONIGIRI` / `CAT` Suit), and clean universal Score, Pause, and Ranking cards.
  - **Pinball & Hanabi (`dcsv`)**: two-deck table (`stage_01` / `stage_02`), boosted plunger launch, 2-finger multitouch (`L-FLIP` + `R-FLIP`), and interactive **Hanabi** fireworks bonus mode.
  - **Circus Party (`/1`, `/2`, `/3` in `dcsv`)**: native `DATA.TCD` (`TCD2`) archive reader, `SPD8` image decoder, and PCM audio playback for **Circus Coaster (`/1`)**, **Forest Fruits (`/2`)**, and **Haunted Doors (`/3`)**, wired to `0x1C (12, 0..5)` clear-state readback.

### D.C.4 & D.C.4 Plus Harmony Fixes

- **Toolbar, Backlog & Settings enabled during choices**: fixed `SceneRunner` and Android JNI touch routing so toolbar buttons (`Backlog`, `Save`, `Load`, `Config`, `OFF`, and the side menu) remain clickable while a choice prompt is on screen.

### Android Downloads

Both APKs use **versionCode 36** and support ARM64 and ARMv7 on Android 5.0 or newer (API 21+).

| File | Purpose |
| --- | --- |
| [Arisa32-v0.8.8.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.8/Arisa32-v0.8.8.apk) | For playing and updating the app (official release key) |
| [Arisa32-v0.8.8-debug.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.8/Arisa32-v0.8.8-debug.apk) | Debug build for testing and troubleshooting |
| [SHA256SUMS.txt](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.8/SHA256SUMS.txt) | SHA-256 checksums for both APKs |

Users on **v0.8.6 / v0.8.7** can update directly without uninstalling. Users on **v0.8.5 or older** must back up saves and uninstall first before installing `Arisa32-v0.8.8.apk`. [v0.8.8 release page](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/tag/v0.8.8)
