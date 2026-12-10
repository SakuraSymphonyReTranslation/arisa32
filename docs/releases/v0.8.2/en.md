[Bahasa Indonesia](id.md) | **English**

# Arisa32 v0.8.2 - Dal Segno editions and D.C.P.C. protagonist names

Arisa32 recognizes All Age as a separate edition of D.S. -Dal Segno-. On Android, the Da Capo Plus Communication (D.C.P.C.) title menu now lets you change the protagonist's given name.

### D.S. -Dal Segno-

- Arisa32 distinguishes the 18+ and All Age editions by their MES script versions (`0x9F9A` and `0xA29A`). The Android library also recognizes the PC executables `DSAO.exe` and `DST.exe`.
- 18+ saves use the `DSAO` prefix, while All Age saves use `DST`. Each edition uses its own save folder. Arisa32 checks that a patch's scripts match the edition before using them.

### D.C.P.C. protagonist name

- On Android, open **Name** from the title menu to enter a given name of up to 10 characters supported by the game. **Default** fills in **純一**, and **Junichi** fills in the Latin spelling. Tap **Save** to apply your choice.
- The name is stored in the D.C.P.C. profile and appears in dialogue and the backlog. Arisa32 can also read the name from the PC version's `system.dat`.

### Android save imports

- ZIP imports check the title and edition before replacing any save files. Arisa32 rejects archives from another title or a different Dal Segno edition.
- Older ZIPs without metadata can still be imported if a native save slot's filename identifies the selected title and edition. If a ZIP without metadata contains only `system.dat`, include a native save slot from the same title.

### Android downloads

Both APKs use **versionCode 30** and support ARM64 and ARMv7 on Android 5.0 or later (API 21+).

| File | Use |
| --- | --- |
| [Arisa32-v0.8.2.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.2/Arisa32-v0.8.2.apk) | For playing and updating the app |
| [Arisa32-v0.8.2-debug.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.2/Arisa32-v0.8.2-debug.apk) | Debug build for testing and troubleshooting |
| [SHA256SUMS.txt](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.2/SHA256SUMS.txt) | SHA-256 checksums for both APKs |

Install the release APK over your existing Arisa32 installation to keep your app data. [v0.8.2 release page](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/tag/v0.8.2)
