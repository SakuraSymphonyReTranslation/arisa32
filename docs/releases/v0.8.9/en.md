[Bahasa Indonesia](id.md) | **English**

# Arisa32 v0.8.9 for Android

## Save/Load and game language fixes

- **Save and Quick Save** now share slots across Indonesian and English patches and the original language of the same game and edition. This update also fixes Quick Save in D.C. III and Dal Segno, including D.S. i.F.
- **Slot titles in D.C. II Dearest Marriage and the D.C. III fandisks** follow the active patch when translations are available. Switching languages refreshes titles without changing save files. Missing translations keep their Japanese titles. This change preserves the title rules for D.C. I and the other D.C. II games.
- **D.C.4 Plus Harmony** reads Save/Load titles from the active language's MES catalogue, including your edits. Reopen the game after editing its MES files. `scenario.ini` is optional. D.C.4 all-age keeps its existing title rules.
- **Patch detection** recognizes an `AdvData` folder nested inside an Indonesian or English patch package. Arisa32 leaves ambiguous packages unselected.
- **Existing Remote Play saves** are combined the first time you open the game or transfer its saves. If you used the same slot in multiple languages, Arisa32 picks the newest save for that slot. The originals remain available under **Manage → Export v0.8.9 saves**.
- **Cloud Save** explains Google sign-in failures and missing Drive permissions. It also displays the error code when Google provides one.

Remote Play reads translated scenario titles from the patch's MES scripts. Patches that translate titles only through INI or EXE files can still show different titles from local playback on your phone.

> [!TIP]
> While connected to your PC, choose **Manage → Remote Play saves → Export ZIP**. Save the file in **Downloads** so you can keep it if you uninstall the app. **Restore ZIP** accepts earlier backups from other languages for the same account and game. Export your current progress first because restoring replaces matching slots and their previews.

## Before updating

- If you use the official **v0.8.6 through v0.8.8** release, install **Arisa32-v0.8.9.apk** over your existing app.
- If you use **v0.8.5 or earlier**, or are switching from debug to release, the signing keys differ. Use **Manage → Export saves** and store the ZIP outside the app folder. Check the backup before uninstalling the old version, then install the release APK and import your saves.

## Play from PC with Arisa32 Bridge

1. Sign in to **Cloud Save** on your phone. You can leave automatic sync off.
2. Open [Arisa32 Bridge](https://github.com/SakuraSymphonyReTranslation/Arisa32-Bridge/blob/main/README.en.md) on your computer, add your games and sign in with the same Google account. Your PC can use Ethernet while your phone uses Wi-Fi as long as the devices can reach each other on the same local network.
3. On your phone, choose **Add game → Play from PC**. Scan the QR code or enter 16 digits in four boxes. Pick a **Remote Play** card and leave Bridge running while you play.

While connected, you can return to the library and launch a game again without scanning another code. Remote Play cards disappear when you disconnect. Arisa32 keeps your progress in private app storage on your phone, separate from local and PC saves. Games stored on your phone work without Bridge or a Google account.

Remote Play saves are separate for each Google account. Switching accounts or disconnecting keeps the previous account's progress. Back it up with **Export ZIP**. These saves do not sync automatically to Drive, and the Remote Play menu does not yet have a save deletion button.

- Use **Manage → Game language** to choose a language for each game. The available languages depend on your edition and the patches on your PC.
- A progress bar shows how many files and folders Arisa32 has checked. In the game, open the three-dot menu and use **Show ping** to toggle the indicator in the lower right.
- Arisa32 reads ahead to reduce pauses during movies and when switching tracks in Music Replay. Playback still depends on your network.

Bridge supports 17 game profiles. See the [illustrated guide](https://github.com/SakuraSymphonyReTranslation/Arisa32-Bridge/blob/main/docs/guide.en.md) for setup, language options and connection help.

## Save while choosing a reply or a destination

- In **D.C.4** and **D.C.4 Plus Harmony**, open the side menu and choose **Save** once the choice or map is ready. **Load** restores available destinations and preserves locked routes.
- Arisa32 can now save a choice even when the dialogue box is empty. Tests covered **D.C.P.C.**, **D.C. II P.C.**, **D.C. II To You**, three editions of **Dal Segno** and **D.S. i.F.**
- Keep separate slots for **D.C. II P.C.** maps and alarms. These slots hold Arisa32-specific data. Compatibility with the original PC games remains unverified for some slots. Wait for movies or transitions to finish before saving.

## White Season and Summer Vacation minigames

- **Jet Coaster** shows the track and both cars. Take a photo as the front car enters a white frame for 1 point. Use **Zoom** on the left above **Help** for red frames worth 2 points. A mistimed shot or the wrong button costs 1 point.
- **Forest Fruits** features changing layouts, enemies and harvests that add or subtract points. The random sequence can differ from the PC version.
- Instructions for both minigames follow the game language. Indonesian and English patches show translated text. Japanese mode uses the original instruction screens.
- Minigame menus now play music for the selected game. **After Banana 1 and 2** have five difficulty levels and leaderboards. Other changes cover routes and costumes in **After Banana 2**, **Pinball & Hanabi** mechanics and **Locked Door**.

## Android downloads

Both APKs use **versionCode 37** and support Android 5.0 or later (ARM64 and ARMv7).

| File | Purpose |
| --- | --- |
| [Arisa32-v0.8.9.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.9/Arisa32-v0.8.9.apk) | For playing and updating the app (official release key) |
| [Arisa32-v0.8.9-debug.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.9/Arisa32-v0.8.9-debug.apk) | Debug build for testing and diagnostics |
| [SHA256SUMS.txt](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.9/SHA256SUMS.txt) | SHA-256 checksums for both APKs |

[Arisa32 guide](https://github.com/SakuraSymphonyReTranslation/arisa32/blob/main/README.en.md#start-playing) · [v0.8.9 release page](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/tag/v0.8.9)
