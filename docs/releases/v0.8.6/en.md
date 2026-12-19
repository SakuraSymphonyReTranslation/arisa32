[Bahasa Indonesia](id.md) | **English**

# Arisa32 v0.8.6 - Dedicated Release Signing Key, Cross-Title Ending Credits & 3-Edition Dal Segno Classification

> [!IMPORTANT]
> **UNINSTALL REQUIRED FOR USERS ON v0.8.5 OR OLDER:**
> Starting with **v0.8.6**, official Arisa32 release APKs are signed with a **dedicated clean release signing key** (no longer the debug key) so updates are safer and less likely to be flagged as debug APKs by Google Play Protect.
> - If you currently have **v0.8.5 or an older version** installed, Android will reject an in-place update because the signing certificate has changed. Please **back up your saves first** (using **Cloud Save** or **Export Saves**; external `AdvData` game folders on storage/MicroSD remain untouched), **uninstall the older Arisa32**, then tap **View Release** to download and install **Arisa32 v0.8.6**.
> - Once you are on **v0.8.6**, future in-app updates to newer versions will install smoothly without uninstalling.

Arisa32 v0.8.6 introduces full **Ending Credits / Staff Roll** support across all supported profiles, **3-edition `D.S. -Dal Segno-` classification** (MangaGamer Store 18+, Steam 18+ Adult Version, and Steam All Age), migration to a **dedicated release signing key**, and multiple fixes across Config, Music Mode, Scenario Replay, fonts, and Cloud Save.

### Dedicated Release Signing Key & Updater Guidance

- **Clean Release Signing Key (RSA-4096)**: official release builds no longer use `debug.keystore`. Release signing credentials are loaded from a local-only `android/keystore.properties` file excluded from version control.
- **Clearer updater error guidance**: when an APK signing certificate differs from the installed app, the updater dialog now explicitly advises backing up saves and uninstalling the old version once.

### Ending Credits & Staff Roll Across All Supported Profiles

- **Universal `var(99, 250)` (BGM finished) fix**: `SceneRunner` and `MesVm` now dynamically report channel-0 BGM playback status so scripted slideshow endings in **`D.C.4 ～Da Capo 4～`**, **`D.C.4 ～Da Capo 4～ Plus Harmony`**, **`D.C. III P.P. ～Da Capo III Platinum Partner～`**, **`D.C. II P.C. ～Da Capo II Plus Communication～`**, **`D.C. II To You ～Da Capo II To You～`**, and **`D.C.P.C. ～Da Capo Plus Communication～`** finish cleanly once the ending song ends instead of hanging.
- **Ending skip & classic armed timers**: mapped `INPUT_SKIP_TARGET` for `dc3pp` (`0x32`), `dcpc` (`0x3D`), and classic `dc2pc`/`dc2ty`/`dc2fl`/`dc2sc` (`0x3C`), and added armed-timer support for `WAIT 12 <n>, 4` in `D.C.P.C.`.
- **Native PCK Ending Credits renderers**: added native ending renderers for **`D.C. III P.P.`** (`ED\GED.PCK`), **`D.S. -Dal Segno-`** (Grand & 5 heroine routes), **`D.S. i.F. -Dal Segno- in Future`** (Grand & 5 heroine routes), **`D.C. III With You`** (`ED.PCK` + heroine montage), and **`D.C. III Dream Days`** (`EDxxx.PCK` + heroine montage).
- **Classic CRX Ending Credits renderers (4:3 pillarbox)**: added 31-page Grand Ending scrolling for **`D.C. II P.C.`** (`1C 11, 1..4`), Grand Ending & route slideshows for **`D.C. II Fall in Love`** (`1C 11, 0/1`), and the 12-page Staff Roll for **`D.C.P.C.`** (`STAFF.mes`, `1D 11, 0`).

### 3-Edition `D.S. -Dal Segno-` Classification & Unified Saves

- **Automatic 3-edition detection**:
  - **`D.S. -Dal Segno-`** (MangaGamer Store 18+ / `DSAO`, version `0x9F9A`).
  - **`D.S. -Dal Segno- (Steam 18+)`** (Steam Adult Version / `DST`, version `0xA29A`, detected via the `"T Adult Version"` marker in `start.mes` or adult CG asset `ev_am11c.crx`).
  - **`D.S. -Dal Segno- (All Age)`** (Steam All Age / `DST`, version `0xA29A`).
- **Unified save directory & language-adaptive scenario titles**: Dal Segno editions store saves cleanly under `AdvData/savedata` with strict edition isolation and scenario titles matching the active patch language.

### UI, Config, Replay, Font & Cloud Save Fixes

- **Live dialogue font size (`18`–`22`)**: extended to all non-D.C.1 titles with immediate live application.
- **Full-line reveal during Skip**: dialogue lines render completely while Skip mode is active on both Android and desktop.
- **`PretendardJP-Bold.ttf` glyph fallbacks**: added safe fallbacks for missing line and symbol glyphs (`─`/`━` → `―`/`—`, `〇`/`◎` → `○`, `♫` → `♪`).
- **`D.C.P.C. ～Da Capo Plus Communication～`**: eliminated the JP→EN text flash during Config fade-in and fixed the missing orange bar on the `Screen Fade Speed` slider.
- **`D.C. III P.P. ～Da Capo III Platinum Partner～`**: fixed Config voice cutoff, pixel-accurate sliders, fade-in overlays, and Music Mode scrolling/selection.
- **Scenario Replay (`dc2dm`, `dc3pp`, `dc3wy`, `dc3dd`)**: added `EFF.CRX`/`EFFBREAK.CRX` break transitions, fixed stuck UI when selecting scenarios in DC3DD/DC3WY, and restored Skip and the Config (`:option`) button in DC2DM Scenario Replay.
- **`D.C. II To You ～Da Capo II To You～`**: fixed `system.dat` loading and title background presentation.
- **More resilient Cloud Save**: folder-agnostic restore and safe cross-language fallback.

### Android downloads

Both APKs use **versionCode 34** and support ARM64 and ARMv7 on Android 5.0 or later (API 21+).

| File | Use |
| --- | --- |
| [Arisa32-v0.8.6.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.6/Arisa32-v0.8.6.apk) | For playing and updating the app (official release key) |
| [Arisa32-v0.8.6-debug.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.6/Arisa32-v0.8.6-debug.apk) | Debug build for testing and troubleshooting |
| [SHA256SUMS.txt](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.6/SHA256SUMS.txt) | SHA-256 checksums for both APKs |

**Users on v0.8.5 or older must uninstall first** (after backing up saves) before installing `Arisa32-v0.8.6.apk`. Starting from v0.8.6 onward, future updates install directly without uninstalling. [v0.8.6 release page](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/tag/v0.8.6)
