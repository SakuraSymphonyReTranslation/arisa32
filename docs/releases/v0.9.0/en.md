[Bahasa Indonesia](id.md) | **English**

# Arisa32 v0.9.0 (New Year Update / Update Tahun Baru)

Happy New Year! Arisa32 0.9.0 adds D.C. After Seasons support, Cloud Save management for Remote Play, and fixes for imported PC progress and D.C.1 fandisk interfaces. Both release and debug APKs also receive size optimizations.

## New support

- **D.C. After Seasons** gets a dedicated profile for scripts, the opening movie, voices, seasonal menus, particles, textboxes, and native PC saves. The CG gallery and extra menus follow the progress checks in the game scripts.
- The catalog recognizes **D.C. Onsen Hen**, **D.C. II Featuring Yun2!**, **C.D. Christmas Days \~Circus Disc Christmas Days\~**, **Circus Disk Christmas Days 2**, and **T.P. Sakura \~Time Paladin Sakura\~**. These five still use Generic Circus when their data does not match a dedicated profile. Catalog recognition does not guarantee that every feature or PC save works.

## PC save imports and manifests

- The shared importer for 18 dedicated profiles accepts PC ZIPs without a manifest using the destination profile and native slot filenames. For archives containing only a system file, the app checks the supported system filename, size, and data structure.
- Adding or removing files while playing on PC no longer blocks an import solely because an older manifest lists a different count. Import metadata uses the accepted file count, and the next export writes an updated manifest. The source ZIP stays unchanged.
- Game and edition identity checks still apply. Some editions share system structures, so a lone `system.dat` cannot always identify an edition uniquely. Select the matching destination game and edition.
- Progress restoration for **D.C.P.C.**, **Summer Vacation**, and **After Seasons** now reads clear flags that were previously missing. D.C., Interview, Another Scene, CG, and replay menus follow their own script requirements. Importing does not unlock content the player has not earned.
- **White Season** and **Summer Vacation** recognize native `system01.dat` data in editions that use that filename.

## Cloud Save for local games and Remote Play

- **Remote Play saves** now provides **Cloud Save** and **Delete saves on this phone**. Deletion asks for confirmation and only affects that destination's data on the device. Local collection saves, PC saves, and Drive backups remain separate.
- Remote Play supports uploads, downloads, two-way synchronization, and retry queues. Automatic synchronization settings still apply.
- **Sync all games** covers the local collection and Remote Play save destinations already recorded for the active account, including while Bridge is disconnected. This manual action also includes games with automatic synchronization disabled.
- When restoring a local collection backup into Remote Play or the reverse, the app shows the source and destination and asks for approval. Different display titles still require compatible game and profile identities.
- If a game folder is deleted manually or its storage is disconnected, the app avoids recreating the old game folder as an empty save folder. It keeps game metadata for reconnection. Recovering deleted data still requires a backup.

## D.C.1 interface fixes

- Config confirmation popups use the panels, buttons, positions, and hit areas from the game scripts and artwork. Settings sliders and backgrounds remain visible while a popup is open.
- **After Seasons** shows Japanese scenario titles in Save/Load slots from the original title table, including in Remote Play. Automatic/latest labels and timestamp formatting follow the PC version.
- **White Season** keeps the `○` choice marker. Stories CG previews now follow empty, partial, and complete progress, with navigation, toolbar hide/show, and Return.
- Scene Replay clears the previous page's titles and dates according to the script commands. Final pages no longer show leftover dates beyond the available scenarios.
- **Summer Vacation** restores all clear flags required by the Interview trigger. The original script sets the requirements without an additional CG percentage check from Arisa32.
- Escape now follows Back behavior in cancellable app dialogs.

## APK size

Release and debug APKs use code and resource shrinking plus native size optimization. Both **ARM64 and ARMv7** remain available. This work does not remove codecs, bundled fonts, game profiles, or user saves.

## Before updating

- Users of official release APKs **v0.8.6 through v0.8.9** can install **Arisa32-v0.9.0.apk** over the existing app. Back up your saves before updating.
- For **v0.8.5 or earlier**, or when switching from debug to release with a different signing key, export saves outside the app folder before uninstalling the old version.
- Before restoring a ZIP or downloading cloud saves, export your current progress. Restoration can replace matching slots and system data.

## Support and testing limits

- Import support does not mean every game's original saves have been tested. Initial slot recognition uses native filenames, and the engine reads slot contents during Load. Generic Circus does not have system validation equivalent to the 18 dedicated profiles.
- The five new catalog titles above have IDs in Bridge, but Android has no dedicated profiles registered for those IDs. Android validation still rejects them for Remote Play.
- Cloud Save testing for these changes used a simulated transport. Sign-in and synchronization against a real Google Drive account have not been retested. Some phone Config popup and Interview flows still need further verification.
- Arisa32 Bridge is a separate PC application. This release updates the Android app. Game files and translation patches are not included.

## Android downloads

Both APKs use **versionCode 38** for **Android 5.0 or later**, with ARM64 and ARMv7.

| File | Purpose |
| --- | --- |
| [Arisa32-v0.9.0.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.9.0/Arisa32-v0.9.0.apk) | For playing and updating the app with the official release key |
| [Arisa32-v0.9.0-debug.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.9.0/Arisa32-v0.9.0-debug.apk) | Debug build for testing and diagnostics |
| [SHA256SUMS.txt](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.9.0/SHA256SUMS.txt) | SHA-256 checksums for both APKs |

[Arisa32 guide](https://github.com/SakuraSymphonyReTranslation/arisa32/blob/main/README.en.md#start-playing) · [v0.9.0 release page](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/tag/v0.9.0)
