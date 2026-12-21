[Bahasa Indonesia](id.md) | **English**

# Arisa32 v0.8.7 - D.C.4 Skip/Auto Fixes, AC-3/DTS Movie Audio, D.C. III Black Screen & Font Sizing, and WY/DD Master Volume Fix

> [!IMPORTANT]
> **Users on v0.8.5 or older must still uninstall first:** Starting with **v0.8.6**, official Arisa32 release APKs use a dedicated release signing key (RSA-4096). If you are already on **v0.8.6**, you can update to **v0.8.7** directly without uninstalling. If you are still on **v0.8.5 or older**, back up your saves first (via **Cloud Save** or **Export Saves**), uninstall the older app, and then install **Arisa32 v0.8.7**.

Arisa32 v0.8.7 fixes **Skip** and **Auto** behavior in **D.C.4** / **D.C.4 Plus Harmony**, adds **AC-3 / E-AC-3 / DTS / AAC-LATM / PCM** movie audio decoders to Android FFmpeg, fixes the stuck **black screen & locked toolbar** in **D.C. III P.P.**, prevents unnecessary **4–5 line textbox font shrinking** across the **D.C. III** series, and fixes the random **Master Volume OFF** bug in `system.dat` for **D.C. III With You** & **D.C. III Dream Days**.

### D.C.4 & D.C.4 Plus Harmony: Skip & Auto Play

- **`Skip Mode` polarity (`var(99, 30)`)**: aligned with D.C.4's `CONFIG.mes` (`1` = **Read only**, `0` = **All**). Previously it was inverted, causing **All** to stop on unread lines. New DC4 profiles default to **Read only**.
- **`Skip Speed` (`var(99, 191)`)**: wired **Normal** (`100 ms`, default `1`) and **Fast** (`30 ms`, value `0`) on both Android and desktop.
- **Auto Play no longer blocked by ambient particles**: removed `particles_active()` from the Android JNI `stAnim` Auto gate so scenes with sakura/dust/sparkle particles keep advancing automatically.
- **Active toolbar indicators & clear stop feedback**: `:auto` and `:rapid`/`:skip` toolbar buttons now light up while active to match PC, and stopping Skip on an unread line in **Read only** mode displays a short notification.

### Android Movie Audio (FFmpeg)

- **Additional audio decoders & parsers**: enabled `aac_latm`, `ac3`, `eac3`, `dca` (DTS), `pcm_s24le`, and `pcm_f32le` (plus `aac_latm`, `ac3`, `dca` parsers) for both `arm64-v8a` and `armeabi-v7a` so movies such as `DC3PP_OP01.mpg` / `DC3PP_OP02.mpg` (MKV/MP4 H.264 + AC-3) play with sound.

### D.C. III Series (`dc3pp`, `dc3wy`, `dc3dd`)

- **Stuck black screen & locked toolbar in `D.C. III P.P.`**: fixed the `0x0E (17, 1)` wipe so it clears the black-screen flag, cleared black state on related transitions, and kept the toolbar and side menu clickable during black-screen dialogue/monologue.
- **D.C. III textbox font sizing**: removed excess line height and padding from the height check and tightened line spacing/monologue baseline for 4–5 lines so fonts (`MS Gothic`, `System Default`, `Pretendard JP Bold`) no longer shrink unnecessarily when space remains.
- **Random Master Volume OFF in `D.C. III With You` & `D.C. III Dream Days`**: fixed the `+4`-byte `system.dat` offset shift from `+0x78` onward (caused by `var(99, 190)`) and mapped `var(99, 225)` (Master Volume) and `var(99, 190)` so saving settings no longer overwrites master volume.

### Android downloads

Both APKs use **versionCode 35** and support ARM64 and ARMv7 on Android 5.0 or later (API 21+).

| File | Use |
| --- | --- |
| [Arisa32-v0.8.7.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.7/Arisa32-v0.8.7.apk) | For playing and updating the app (official release key) |
| [Arisa32-v0.8.7-debug.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.7/Arisa32-v0.8.7-debug.apk) | Debug build for testing and troubleshooting |
| [SHA256SUMS.txt](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.7/SHA256SUMS.txt) | SHA-256 checksums for both APKs |

Users on **v0.8.6** can update directly without uninstalling. Users on **v0.8.5 or older** must back up saves and uninstall first before installing `Arisa32-v0.8.7.apk`. [v0.8.7 release page](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/tag/v0.8.7)
