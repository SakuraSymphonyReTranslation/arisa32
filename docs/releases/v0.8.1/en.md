[Bahasa Indonesia](id.md) | **English**

# Arisa32 v0.8.1 - Da Capo Plus Communication (D.C.P.C.) support

The December 10, 2026 release adds a dedicated **Da Capo Plus Communication (D.C.P.C.)** profile. Arisa32 detects the PC game data and runs the D.C.P.C. opening movie, menus, and story scripts on Android and Windows.

### New support

- **Game interface** uses the original artwork for the title screen, Config, dialogue choices, in-game menu, and Save/Load screens. Slots display the in-story date and save timestamp.
- **Extras** includes Scenario Replay, the CG gallery, Music, and Interview. Replay entries and CG variants unlock with story progress. Leaving a replay asks for confirmation and returns to the current category.
- **PC saves** can be loaded from `AdvData/SaveData`. Autosaves, the latest-save copy, and manual slots use the D.C.P.C. PC format at supported save points. The `.dat.arisa` companion stores additional scene details for Arisa32, and older `.dc4sav` saves can still be loaded.
- **Visual effects** include menu and save-load transitions, screen shake, and falling cherry blossom petals. Players can browse dialogue history and return to the current line.

### D.C.P.C. fixes

- **System Voice** uses the selected character for the startup logo, title greeting, and buttons with voice clips. Character previews and the Voice slider play their samples. The selected character or **Off** is kept after reopening the game or loading a save.
- **Skip** pauses at dialogue choices and resumes after the player picks an answer.
- **Exit** opens the PC-style **End Game?** confirmation. **No** or **Back** closes the dialog. On Android, **Yes** returns to the Arisa32 game list without attempting to write a pause checkpoint.

### Android downloads

Both APKs use **versionCode 29** and support ARM64 and ARMv7 on Android 5.0 or later (API 21+).

| File | Use |
| --- | --- |
| [Arisa32-v0.8.1.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.1/Arisa32-v0.8.1.apk) | Regular play and app updates |
| [Arisa32-v0.8.1-debug.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.1/Arisa32-v0.8.1-debug.apk) | Debug build for testing and troubleshooting |
| [SHA256SUMS.txt](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.1/SHA256SUMS.txt) | SHA-256 checksums for both APKs |

Install the release APK over your existing Arisa32 installation to keep your app data. [v0.8.1 release page](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/tag/v0.8.1)
