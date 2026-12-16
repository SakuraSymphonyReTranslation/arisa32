[Bahasa Indonesia](id.md) | **English**

# Arisa32 v0.8.3 - D.C. III Fandisk Support & Visual Effect Optimization

Arisa32 adds dedicated profile support for three Da Capo III fandisk titles — **D.C. III P.P. ～Da Capo III Platinum Partner～**, **D.C. III With You ～Da Capo III With You～**, and **D.C. III Dream Days ～Da Capo III Dream Days～** — along with expanded particle and transition visual effects for the **Da Capo II** series and low-end device intensity optimization.

### D.C. III Fandisk Series (`dc3pp`, `dc3wy`, `dc3dd`)

- **D.C. III P.P. ～Da Capo III Platinum Partner～ (`dc3pp`, `0xA09A`)**: full support for the title flow, opening movie, Config (window transparency sliders, character System Voice picker, and persistent settings), PC-compatible Save/Load (`DC3PP01..80.dat` + `.dat.arisa` + `system.dat`) with scenario titles matching the active language/patch, route choices (`CHOICE`), crisp Backlog with facelogs & voice replay, Extra (CG Mode, Music Mode, Scenario Mode, and touch-interactive P.P. Mode with video unlocked by route completion), plus circular transitions, screen shake, and falling sakura petals.
- **D.C. III With You ～Da Capo III With You～ (`dc3wy`, `0xA09F`)** & **D.C. III Dream Days ～Da Capo III Dream Days～ (`dc3dd`, `0xA0A3`)**: opening movie (`gop.mpg` resolved per language/patch), sky-to-campus title intro, scenario picker, accurate date cards, sprite placement & facelogs, Backlog with voice replay & scene-jump confirmation (plus scene previews in DC3DD), Extra (CG Mode, Scenario Mode, and Music Mode), seamless BGM looping across menus and scenes, and cross-patch PC saves (`DC3WY00..80.dat` / `DC3DD00..80.dat` + `.dat.arisa` + `system.dat`).
- **Scenario Mode Replay & Toolbar**: during scenario replay in DC3PP, DC3WY, and DC3DD, the Side Menu is disabled and Back opens the replay-exit confirmation popup; `QS`, `QL`, `Save`, and `Load` icons on the textbox toolbar remain visible in their dimmed disabled state and cannot be clicked, while active controls (`Voice`, `Auto`, `Skip`, `Backlog`, `Config`, `OFF`) stay usable.
- **Dialogue & skip fixes**: fixed character voices repeating on unvoiced monologue lines, made fast-skip reusable while rendering each line completely before advancing, and enabled Scene Jump during replay.

### Da Capo II & Da Capo III Visual Effects + Low-End Optimization

- **Da Capo II particles & transitions (`dc2pc`, `dc2ty`, `dc2sc`, `dc2fl`, `dc2dm`)**: added sakura petals, snow, sakura + snow mix, intensity-scaled rain (drizzle, steady, heavy), and white screen transitions (`0x0D` modes `13` and `20`), including particle recovery when loading PC saves.
- **Da Capo III weather effects**: added glowing white snow orbs (`EFFYUKI`), intensity-scaled rain (`EFFRAIN`), and sakura petals.
- **D.C. 4 / D.C. 4 Plus Harmony–style performance optimization**: static background and character sprites stay cached in `scene_frame_` instead of recomposing every particle frame, paired with pure-integer particle and rain blitters to stay smooth on budget SoCs (such as Helio P35 / P81 and Snapdragon 435).
- **`Visual effect` intensity levels**: added **High**, **Normal (Optimal)**, **Low (Light)**, and **Off** choices across Da Capo 4, Da Capo III, Da Capo II, D.C.P.C., and Dal Segno.

### Android downloads

Both APKs use **versionCode 31** and support ARM64 and ARMv7 on Android 5.0 or later (API 21+).

| File | Use |
| --- | --- |
| [Arisa32-v0.8.3.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.3/Arisa32-v0.8.3.apk) | For playing and updating the app |
| [Arisa32-v0.8.3-debug.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.3/Arisa32-v0.8.3-debug.apk) | Debug build for testing and troubleshooting |
| [SHA256SUMS.txt](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.3/SHA256SUMS.txt) | SHA-256 checksums for both APKs |

Install the release APK over an existing Arisa32 installation to keep your app data. [v0.8.3 release page](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/tag/v0.8.3)
