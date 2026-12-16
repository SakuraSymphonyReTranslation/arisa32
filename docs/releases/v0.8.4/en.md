[Bahasa Indonesia](id.md) | **English**

# Arisa32 v0.8.4 - D.C. III Fandisk Fixes, Font Settings, D.C. II Load Transitions & App Size Optimization

Arisa32 v0.8.4 refines rendering and compatibility across the **D.C. III** fandisk series (**D.C. III P.P. ～Da Capo III Platinum Partner～**, **D.C. III With You ～Da Capo III With You～**, and **D.C. III Dream Days ～Da Capo III Dream Days～**), adds circle-break load transitions across the **D.C. II** series, separates Da Capo III and Dal Segno core modules, and significantly reduces installed Android storage usage with zero feature loss.

### D.C. III Fandisk Series (`dc3pp`, `dc3wy`, `dc3dd`)

- **PC-accurate sprite coordinates & scaling**: fixed loading of `_B` close-up sprite variants (`preserve_variant`) across **DC3PP**, **DC3WY**, and **DC3DD** with safe fallback, and aligned native save sprite coordinate offsets (`cur_x`, `cur_y`) when reading and writing `DC3WY*.dat` and `DC3DD*.dat` saves so characters no longer shrink or snap to center.
- **Black-screen scene fix (DC3WY & DC3DD)**: cleared the internal screen-black state whenever a new background is loaded or a screen shake (`0E 3/4/6/17`) runs after a fade-to-black (`0E 2`), ensuring backgrounds and character sprites always appear properly.
- **Authentic shrinking-circle transitions (`EFFBREAK.CRX` / `EFF.CRX`)**: restored circle-break transitions for loading saves, returning to the title screen, selecting scenarios (`sceselect`), and entering/exiting **Scenario Mode Replay** in **DC3WY** & **DC3DD**, independent of legacy `var(99, 10)` state and with synchronized title background + menu fade-in order.
- **Dialogue font size (`18`–`22`) & DC2DM-style 3-font rendering**: unlocked live **Dialogue font size (`18`–`22`)** controls for **DC3PP**, **DC3WY**, and **DC3DD** across both the textbox and Backlog, applying DC2DM's **MS Gothic** (`face_index = 0`, crisp fixed-grid + slender Latin ratio), **Pretendard JP Bold** (proportional + vertical auto-fit), and **System default** styles while preserving DC3's native word-wrap.
- **D.C. III Dream Days (`dc3dd`) Save/Load & Backlog fixes**:
  - Rendered scene preview thumbnails inside Save/Load slot cards, fixed overlapping `1/10p` page digits, added the `QLOAD` shortcut alongside exact `LOAD.mes` positions for `NEW` and `AUTO`, and aligned all 10 manual slots per page with the PC layout.
  - Fixed the `サムネイルを有効にする` checkbox checkmark placement in Backlog so it sits cleanly inside the rounded box, and added persistent drag/tap selection on the left preview column across all 4 rows without snapping back to the bottom.
- **Patch-aware Save/Load scenario titles**: extracted scenario titles directly from active patch `MES/sce_*.mes` scripts (including `sce_all.mes` in DC3DD) so Save/Load captions automatically follow Indonesian, English, or Japanese patch data.

### D.C. II Series & Code Structure

- **D.C. II load transitions (`dc2pc`, `dc2ty`, `dc2sc`, `dc2fl`)**: enabled `0D 14` (`EFF.CRX`) circle-break load transitions for **D.C. II Plus Communication (`dc2pc`, `0D 14, 5`)** and **D.C. II To You (`dc2ty`, `0D 14, 4`)**, matching **D.C. II Spring Celebration** and **D.C. II Fall in Love** per each title's native `LOAD.mes`.
- **Clean Da Capo vs Dal Segno separation**: moved Da Capo III–specific scene logic into its own `scene_dacapo.cpp` module separate from `scene_dalsegno.cpp`, leaving Da Capo 4, Da Capo II, and Dal Segno unaffected.

### Android Installed Size Optimization

- Loaded bundled fonts (`MSGOTHIC.TTC` and `PretendardJP-Bold.ttf`) directly from APK assets into memory (`FontRenderer::load_memory`) instead of extracting 12.2 MB of duplicates into private storage, with automatic startup cleanup of legacy bundled copies while preserving user-imported custom fonts.
- Enabled `-Os`, `--gc-sections`, `--icf=safe`, and `c++_static` (eliminating `libc++_shared.so`), bringing installed storage size down from around 40 MB to roughly 25–26 MB without dropping any features, video codecs, or ARM64/ARMv7 ABI support.

### Android downloads

Both APKs use **versionCode 32** and support ARM64 and ARMv7 on Android 5.0 or later (API 21+).

| File | Use |
| --- | --- |
| [Arisa32-v0.8.4.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.4/Arisa32-v0.8.4.apk) | For playing and updating the app |
| [Arisa32-v0.8.4-debug.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.4/Arisa32-v0.8.4-debug.apk) | Debug build for testing and troubleshooting |
| [SHA256SUMS.txt](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.4/SHA256SUMS.txt) | SHA-256 checksums for both APKs |

Install the release APK over an existing Arisa32 installation to keep your app data. [v0.8.4 release page](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/tag/v0.8.4)
