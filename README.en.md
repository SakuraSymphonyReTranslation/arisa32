# Arisa32

[Bahasa Indonesia](README.md) | **English**

<img align="right" src="android/launcher-icon.png" width="80" alt="Arisa32 app icon on Android">

Play **Da Capo** and **Dal Segno** on Android with your own game files. Once the files are on your phone, you can play offline without a PC or a Google account.

[Download the Android APK](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/latest) · [v0.9.0 New Year Update](docs/releases/v0.9.0/en.md) · [Version history](CHANGELOG.md)

## Contents

- [Start playing](#start-playing)
- [Supported games](#supported-games)
- [Choose a game language](#choose-a-game-language)
- [Back up and restore saves](#back-up-and-restore-saves)
- [Play from PC](#play-from-pc)
- [About the project](#about-the-project)

## Start playing

You'll need Android 5.0 or later (ARM64 or ARMv7) and a legal copy of a supported game. Supply your own game files and any translation patches.

1. Open **Assets** on the [releases page](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/latest). Download and install **Arisa32-v0.9.0.apk**. The file ending in `-debug.apk` is for testing.
2. Copy the entire game folder to your phone. If the game is already on a microSD card or a USB OTG drive, choose **External Storage** from the menu in the next step.
3. Open Arisa32 and tap **+ Select Game Folder**. If you already have games in your library, tap **+ Add game**.
4. Pick your game and edition, then tap **Choose folder (Document Picker / SAF)**. Open `AdvData` and grant Arisa32 access to that folder.
5. When the game appears in your library, tap **Launch**.

> [!IMPORTANT]
> **The 0.9.0 New Year Update** adds D.C. After Seasons, Cloud Save for Remote Play, PC save imports without manifests, and D.C.1 gallery and menu fixes. Read the [release notes](docs/releases/v0.9.0/en.md) for details and support limits.

You can update official release v0.8.6 through v0.8.9 directly without uninstalling. If you're on v0.8.5 or earlier, or switching from debug to release, [back up your saves](#back-up-and-restore-saves) outside the app folder before uninstalling the old version.

## Supported games

Arisa32 recognizes 26 titles on your phone. Choose the edition you own so the app can find the right scripts and saves.

| Series | Games and editions |
| --- | --- |
| D.C. | Da Capo, Plus Communication, White Season, Summer Vacation, After Seasons, Dream X'mas, Onsen Hen |
| D.C. II | Da Capo II, Spring Celebration, Plus Communication, To You, Fall in Love, Dearest Marriage, Featuring Yun2! |
| D.C. III | Da Capo III, Da Capo III R, P.P. (Platinum Partner), With You, Dream Days |
| D.C.4 | Da Capo 4, Plus Harmony |
| D.S. | Dal Segno (MangaGamer 18+, Steam 18+ or Steam All Ages), Dal Segno in Future (D.S. i.F.) |
| Collab / Alt | C.D. Christmas Days \~Circus Disc Christmas Days\~, Circus Disk Christmas Days 2, T.P. Sakura \~Time Paladin Sakura\~ |

Feature support varies by title. Catalog titles using the Generic Circus fallback do not have save validation equivalent to dedicated profiles. **D.C.4 Fortunate Departures** and **D.C.4 Sweet Harmony** use a different engine and are currently unsupported.

## Choose a game language

To play in the original language of your edition, all you need is `AdvData`. Keep translation patches in separate folders to preserve the original files. Here's an example for D.C. II Plus Communication with both Indonesian and English patches.

```text
DC2PC/
├── AdvData/
├── id_data/
└── eng_data/
```

1. On the game card, tap **Manage → Import language pack**.
2. Choose the language and text encoding recommended by the patch author. Select `id_data` for Indonesian or `eng_data` for English.
3. Open **Manage → Game language** to switch languages. You can keep using the same slots when you switch patches or return to the original language of the same game and edition. Slot titles follow the active language when a translation is available.

## Back up and restore saves

When a story choice or map appears, open the side menu and choose **Save**. On supported screens, **Load** brings back the same options. If you also play **D.C. II P.C.** on PC, use separate slots for map and alarm saves in Arisa32.

- **Create a backup** with **Manage → Export saves**. Keep the ZIP outside the app folder. Include `.dat.arisa` files when available to preserve more of the scene.
- **Restore a backup** with **Manage → Import saves** for the same game and edition.
- PC ZIPs without manifests can be recognized using the destination profile and supported native files. File counts changed by PC play follow the actual import contents. System-only data still requires a matching structure.
- **Cloud Save** is optional and covers the local collection and Remote Play saves recorded for the active account. Moving a backup between them asks for approval. See the [privacy policy](PRIVACY.md#english).

## Play from PC

Short on phone storage? [Arisa32 Bridge](https://github.com/SakuraSymphonyReTranslation/Arisa32-Bridge/blob/main/README.en.md) lets your phone read game files from Windows, Linux or macOS. The game runs on your phone. **Bridge requires Arisa32 on Android**. See the [Bridge profile list](https://github.com/SakuraSymphonyReTranslation/Arisa32-Bridge/blob/main/README.en.md#supported-games). Android cannot yet accept Onsen Hen, Featuring Yun2!, Christmas Days 1 and 2, or T.P. Sakura as Remote Play profiles.

1. Connect both devices to the same home network. Your PC can use Ethernet while your phone uses Wi-Fi.
2. Sign in to **Cloud Save** on your phone. In Bridge, add your games and sign in with the same Google account.
3. In Arisa32, tap **Add game → Play from PC → Scan QR**. For an empty library, start with **Select Game Folder**.
4. Choose a **Remote Play** card. Keep the PC on and Bridge running while you play.

The cards stay in your library after you exit a game while connected. If you disconnect, reconnect with the same account and game to access your saves again.

**Where is my progress?** Arisa32 keeps Remote Play saves and quick saves in the app’s private storage on your phone, separate from local and PC saves. All languages share the same slots. While connected, use **Manage → Remote Play saves → Export ZIP** and save the file in **Downloads** before uninstalling the app or clearing its data.

That menu also provides **Cloud Save** and **Delete saves on this phone**. **Sync all games** covers local and Remote Play saves recorded for the active account even while Bridge is disconnected.

If you used the same slot in several languages in the first v0.8.9 release, Arisa32 picks the newest save for each slot. Use **Manage → Export v0.8.9 saves** to retrieve the originals by language. Back up your current progress before choosing **Restore ZIP**, which replaces matching slots and their previews.

[Illustrated guide to pairing, patches and connection issues](https://github.com/SakuraSymphonyReTranslation/Arisa32-Bridge/blob/main/docs/guide.en.md)

## About the project

Arisa32 is an independent project for studying and preserving CIRCUS adv32 games. The respective owners retain the rights to their trademarks and game assets. CIRCUS does not publish this app.

The Android app uses **Java and C++**, connected through JNI. Large language models (LLMs) assisted with the code and documentation. The app keeps the package name `org.dc4engine` so updates can find your existing data.

[Android build guide](android/README.md) · [Development and testing](docs/development.en.md) · [Report a problem](https://github.com/SakuraSymphonyReTranslation/arisa32/issues)
