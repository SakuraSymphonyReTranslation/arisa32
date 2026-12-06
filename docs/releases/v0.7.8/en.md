[Bahasa Indonesia](id.md) | **English**

# Arisa32 v0.7.8 - DC2DM Music Mode, safer save import, and library detection

The December 6, 2026 release fixes missing track titles and playback in **D.C. II Dearest Marriage** Music Mode, hardens Android save imports across direct folders, SAF, and ZIP archives, unifies game library preset discovery, and flattens nested control flow across the Android and C++ codebase.

### D.C. II Dearest Marriage · Music Mode

- Tracks **068** (*センチメンタルパレット*, `112.pcm`), **069** (*Happy Sensation*, `113.pcm`), **070** (*キセキの足跡*, `114.pcm`), and **047** (*ｈａｐｐｙ　ａｓ　ａ　ｌａｒｋ*, `214.pcm`) now display their real titles and play directly instead of staying locked as `????????`.
- On PC, the three opening themes play as video files (`DC2DM_OP01` through `DC2DM_OP03`) rather than through the BGM command, so `system.dat` never marks their bits in bank 96. Inspecting `DC2DM.EXE` service `213` confirmed that the original PC runtime lists and plays all 73 Music Mode entries without checking bank 96.
- D.C.4's playlist flag `100[21]` no longer blocks BGM playback in D.C. II Dearest Marriage Music Mode. Unlock behavior for other game profiles is unchanged.

### Android save import (direct folder, SAF, and ZIP)

- Direct folder, Android folder picker (SAF), and ZIP archive imports now share one atomic replacement path. Each file is written to a unique temporary file in the destination folder, synced to disk, closed, and moved into place with `renameTo()`.
- If a source file is empty, unreadable, fails mid-stream, or hits a blocked destination, existing save files stay intact and temporary files are removed.
- Under SAF, files in the current directory are processed before descending into `SaveData` or `SaveGame` subfolders. Nested saves keep priority over duplicate parent files regardless of the order returned by the Android documents provider.

### Game library detection and profiles

- Preset library scans now use one `GameTitle` table for standard paths and title matching, checking standard locations first and rejecting conflicting editions (such as D.C. III vs D.C. III R, D.C. I/II Plus Communication, and Dal Segno vs D.S. i.F.).
- Fixed folder matching for D.C. III installations whose folder names contain the letter `r` (such as `Da Capo 3 JP Ver`) while keeping ADV32 D.C. III as a Japanese base with optional `id_data` or `eng_data` patch packs.
- Shared movie lookup (`MovieFiles`) and standard scenario title resolution now cover D.C.4, D.C.4 Plus Harmony, D.C. II, and generic CIRCUS profiles, while preserving Dal Segno's own movie resolver.

### Core codebase maintenance

- Flattened deeply nested conditional branches in `Arisa32Activity`, JNI touch and pause handlers, and the C++ core (`SceneRunner::dispatch_layer_command`, `SceneRunner::restore_state`, and `SystemMenu::activate_confirmed`) while preserving save compatibility and runtime behavior.

### Test coverage

- Host Java checks passed **698** profile checks (`ProfileChecks`), **356** export/import checks (`ExportChecks`), and release-notes validation (`ReleaseNotesChecks`).
- Isolated SAF instrumentation on Android 16 (API 36, iQOO Z9x 5G) passed **148** checks, covering URI permission isolation, subfolder precedence under reversed cursor order, 0-byte files, mid-stream FUSE `EIO` read errors, blocked destinations, and `.tmp` cleanup.
- Desktop CTest passed **45 of 46** suites (1 skipped because `DC2TY_DATA` is unset; 0 failed), including a new D.C. II Dearest Marriage Music Mode catalogue regression.
- The arm64 JNI replay probe on an API 36 device passed 9 replay cases, CP932 space normalization, 24 map routes (including save and restart), and 4 locked progression cases.

### Android downloads

Both APKs use **versionCode 26** and support ARM64 and ARMv7 on Android 5.0 or later (API 21+).

| File | Use |
| --- | --- |
| [Arisa32-v0.7.8.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.7.8/Arisa32-v0.7.8.apk) | Regular play and in-app updates |
| [Arisa32-v0.7.8-debug.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.7.8/Arisa32-v0.7.8-debug.apk) | Debug build for testing and troubleshooting |
| [SHA256SUMS.txt](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.7.8/SHA256SUMS.txt) | SHA-256 checksums for both APKs |

Install the release APK over your existing Arisa32 installation to keep your app data. [v0.7.8 release page](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/tag/v0.7.8)
