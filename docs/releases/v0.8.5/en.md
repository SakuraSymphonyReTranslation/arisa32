[Bahasa Indonesia](id.md) | **English**

# Arisa32 v0.8.5 - Encrypted Google Drive Cloud Save, Save Management & Native NEON Optimization

Arisa32 v0.8.5 introduces **encrypted Google Drive Cloud Save (AES-256-GCM)** with one-tap Android Google Account sign-in, cloud and local save cleanup tools, one-tap library list reset, and **ARM NEON** native blitting/transition optimizations alongside cleaner **D.C. III** module separation.

### Encrypted Google Drive Cloud Save (1-Tap Sign-In)

- **Beginner-friendly 1-tap sign-in**: a responsive **`CLOUD SAVE`** button sits beside **`+ ADD GAME`** and uses Android's native Google Account Picker with zero manual OAuth Client ID configuration.
- **On-device AES-256-GCM encryption (`appDataFolder`)**: all save files (`.dat`, `.dat.arisa`, `*.preview.bmp`, `*.preview.txt`, `*.icon`, `system.dat`, `system-profile.dat`, and `read-lines.txt`) are compressed and encrypted on-device before uploading to the hidden private `appDataFolder` in each user's own Google Drive.
- **Dual encryption modes**:
  - **Automatic (Default)**: encrypted ciphertext in Google Drive with zero-password restore across devices and account switches.
  - **Custom Passphrase (Optional, E2EE)**: full user-key end-to-end encryption.
- **Flexible sync over Wi-Fi & mobile data**: supports **Two-way Sync**, forced **Upload (`Local -> Cloud`)**, forced **Download (`Cloud -> Local`)** with automatic local safety backup (`pre-sync-backup.zip`) and `read-lines.txt` union merge, configurable schedule (**Manual**, **When closing game**, **On open & close**), and clear network selection (**Wi-Fi & Mobile data (Recommended)** by default or **Wi-Fi only**).
- **Offline queue & clear retry notifications**: when offline, on an unstable connection, or when Google Drive reports high traffic (*HTTP 429 / 500–504*), Arisa32 displays a clear localized reason and automatically queues the game (`CLOUD (N)`) for background resumption via `JobScheduler`.
- **Safe account switching**: signing out or switching Google accounts keeps all local saves intact, allowing users to download from Account A, switch to Account B, and upload cleanly.
- **Browse & delete Cloud Backups (`Manage cloud saves`)**: inspects Google Drive storage directly to list every backed-up title (even games not currently in the local library), clearly distinguishing **D.S. -Dal Segno- (All Age)** vs **D.S. -Dal Segno- (Uncensored)** and all supported Da Capo titles, with multi-select deletion or delete-all (keeping local saves safe).

### Local Save & Library Management

- **Clean per-game local save wipe**: **`MANAGE` → `Delete local saves`** removes all local saves, internal save mirrors, and pause checkpoints for a title so users can start fresh or restore cleanly from Cloud Save, while respecting Dal Segno edition boundaries and protecting `AdvData` and Cloud Saves.
- **Device-wide local save wipe**: **`SETTINGS` → `GAME STORAGE` → `Delete all local saves`** cleanly erases all local saves and orphaned internal save folders across the device.
- **One-tap library list reset**: **`SETTINGS` → `GAME STORAGE` → `Clear game library`** clears all game entries from Arisa32's main list only while leaving all game folders and local/cloud saves completely untouched on storage for easy re-scanning.
- **Cleaner `MANAGE` menu**: removed the legacy `Rename game` item and grouped all save actions together.

### Native Performance & Code Structure

- **Bit-exact ARM NEON acceleration**: vectorized 1:1 sprite compositing (`blit_row_unit`) and non-masked fade/crossfade blending (`blend_fade_row`) on ARM64/ARMv7, plus zero-allocation `blit_subrect` / `blit_chip` without changing visual output.
- **Dedicated D.C. III module (`scene_dc3series.cpp`)**: isolated D.C. III series logic cleanly from `scene_dalsegno.cpp`, added optional desktop `-DARISA32_ASAN=ON` support, and added unit tests covering Cloud Save encryption/packaging and safe local save cleanup.
- **Official Privacy Policy**: added bilingual [PRIVACY.md](../../../PRIVACY.md) (Indonesian & English).

### Android downloads

Both APKs use **versionCode 33** and support ARM64 and ARMv7 on Android 5.0 or later (API 21+).

| File | Use |
| --- | --- |
| [Arisa32-v0.8.5.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.5/Arisa32-v0.8.5.apk) | For playing and updating the app |
| [Arisa32-v0.8.5-debug.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.5/Arisa32-v0.8.5-debug.apk) | Debug build for testing and troubleshooting |
| [SHA256SUMS.txt](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.5/SHA256SUMS.txt) | SHA-256 checksums for both APKs |

Install the release APK over an existing Arisa32 installation to keep your app data. [v0.8.5 release page](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/tag/v0.8.5)
